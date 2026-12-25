// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "SemaQuery.h"

#include <clang/AST/ASTConsumer.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/Specifiers.h>
#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/FrontendAction.h>
#include <clang/Frontend/FrontendPluginRegistry.h>
#include <clang/Sema/Lookup.h>
#include <clang/Sema/Scope.h>
#include <clang/Sema/Sema.h>
#include <clang/Sema/SemaConsumer.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringRef.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace clang::tidy::aobus
{
  namespace
  {
    // A host can analyze several translation units at once.
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
    thread_local Sema* currentSema = nullptr;
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
    thread_local CompilerInstance* currentCompiler = nullptr;

    // Clang can build a module while it analyzes the translation unit that imports it.
    class SemaKeeper final : public SemaConsumer
    {
    public:
      explicit SemaKeeper(CompilerInstance& compiler)
        : _compiler{compiler}
      {
      }

      void InitializeSema(Sema& sema) override
      {
        _outerSema = std::exchange(currentSema, &sema);
        _outerCompiler = std::exchange(currentCompiler, &_compiler);
      }

      void ForgetSema() override
      {
        currentSema = _outerSema;
        currentCompiler = _outerCompiler;
      }

    private:
      CompilerInstance& _compiler;
      CompilerInstance* _outerCompiler = nullptr;
      Sema* _outerSema = nullptr;
    };

    class SemaKeeperAction final : public PluginASTAction
    {
    public:
      std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance& compiler, StringRef /*file*/) override
      {
        return std::make_unique<SemaKeeper>(compiler);
      }

      bool ParseArgs(CompilerInstance const& /*compiler*/, std::vector<std::string> const& /*arguments*/) override
      {
        return true;
      }

      ActionType getActionType() override { return AddBeforeMainAction; }
    };

    FrontendPluginRegistry::Add<SemaKeeperAction> const kRegistration{"aobus-tidy-sema", "Keeps Sema for the checks"};

    DeclContext& scopeOf(DynTypedNode place, ASTContext& context)
    {
      while (true)
      {
        if (auto const* declaration = place.get<Decl>(); declaration != nullptr)
        {
          auto const* scope = dyn_cast<DeclContext>(declaration);
          // Sema keeps its current scope as a mutable pointer.
          // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
          return const_cast<DeclContext&>(scope != nullptr ? *scope : *declaration->getDeclContext());
        }

        auto const parents = context.getParents(place);

        if (parents.empty())
        {
          return *context.getTranslationUnitDecl();
        }

        place = parents[0];
      }
    }

    // Skips what the source does not spell. Unlike IgnoreUnlessSpelledInSource, it keeps casts such as T{x} whole.
    Expr const* spelledPart(Expr const* expression)
    {
      while (true)
      {
        expression = expression->IgnoreImplicit()->IgnoreParens();
        Expr const* inner = nullptr;

        if (auto const* construct = dyn_cast<CXXConstructExpr>(expression);
            construct != nullptr && !isa<CXXTemporaryObjectExpr>(construct) && !construct->isListInitialization() &&
            construct->getNumArgs() != 0 && (construct->getNumArgs() == 1 || construct->getArg(1)->isDefaultArgument()))
        {
          inner = construct->getArg(0);
        }
        else if (auto const* call = dyn_cast<CXXMemberCallExpr>(expression);
                 call != nullptr && isa_and_present<CXXConversionDecl>(call->getMethodDecl()))
        {
          inner = call->getImplicitObjectArgument();
        }

        if (inner == nullptr || inner->getSourceRange() != expression->getSourceRange())
        {
          return expression;
        }

        expression = inner;
      }
    }

    // The source could name several functions, but only the selected one is left.
    bool isSelectedFunction(Expr const& argument)
    {
      auto const* expression = argument.IgnoreParens();

      if (auto const* address = dyn_cast<UnaryOperator>(expression); address != nullptr)
      {
        expression = address->getSubExpr()->IgnoreParens();
      }

      auto const* reference = dyn_cast<DeclRefExpr>(expression);
      auto const* function = reference != nullptr ? dyn_cast<FunctionDecl>(reference->getDecl()) : nullptr;
      return function != nullptr && (reference->hadMultipleCandidates() ||
                                     (function->isTemplateInstantiation() && !reference->hasExplicitTemplateArgs()));
    }
  } // namespace

  Sema* semaFor(ASTContext const& context)
  {
    return currentSema != nullptr && &currentSema->getASTContext() == &context ? currentSema : nullptr;
  }

  CompilerInstance* compilerFor(ASTContext const& context)
  {
    return semaFor(context) != nullptr ? currentCompiler : nullptr;
  }

  FileScope::FileScope(Sema& sema)
    : _sema{sema}, _outer{sema.TUScope}, _scope{nullptr, Scope::DeclScope, sema.getDiagnostics()}
  {
    _scope.setEntity(sema.getASTContext().getTranslationUnitDecl());
    _sema.TUScope = &_scope;
  }

  FileScope::~FileScope()
  {
    _sema.TUScope = _outer;
  }

  SemaQuery::SemaQuery(Sema& sema, DynTypedNode const& place)
    : _sema{sema}
    , _fileScope{sema}
    , _wereDiagnosticsSuppressed{sema.getDiagnostics().getSuppressAllDiagnostics()}
    , _scope{sema, &scopeOf(place, sema.getASTContext())}
    // Constant expressions still count, because braces accept a constant that fits.
    , _evaluation{sema, Sema::ExpressionEvaluationContext::UnevaluatedList}
    , _trap{sema, true}
    , _errors{sema.getDiagnostics()}
  {
    // The trap leaves the errors in templates that a query instantiates.
    _sema.getDiagnostics().setSuppressAllDiagnostics(true);
    _sema.PushFunctionScope();
  }

  SemaQuery::~SemaQuery()
  {
    _sema.PopFunctionScopeInfo();
    _sema.getDiagnostics().setSuppressAllDiagnostics(_wereDiagnosticsSuppressed);
  }

  bool SemaQuery::hasFailed() const
  {
    return _trap.hasErrorOccurred() || _errors.hasErrorOccurred();
  }

  Expr* SemaQuery::writtenArgument(Expr const& argument)
  {
    auto const* expression = spelledPart(&argument);
    auto const* construct = dyn_cast<CXXConstructExpr>(expression);

    // Braces without a type only have one because of their present use.
    if (isa<InitListExpr, CXXStdInitializerListExpr>(expression) ||
        (construct != nullptr && construct->isListInitialization() && !isa<CXXTemporaryObjectExpr>(construct)))
    {
      auto optElements = writtenElements(*expression);
      auto const location = expression->getExprLoc();
      return optElements ? _sema.ActOnInitList(location, *optElements, location).get() : nullptr;
    }

    // Sema takes mutable expressions, but only wraps them.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
    return isSelectedFunction(*expression) ? nullptr : const_cast<Expr*>(expression);
  }

  std::optional<SmallVector<Expr*, 4>> SemaQuery::writtenArguments(ArrayRef<Expr const*> arguments)
  {
    auto written = SmallVector<Expr*, 4>{};

    for (auto const* argument : arguments)
    {
      if (argument->isDefaultArgument())
      {
        break;
      }

      written.push_back(writtenArgument(*argument));

      if (written.back() == nullptr)
      {
        return std::nullopt;
      }
    }

    return written;
  }

  std::optional<SmallVector<Expr*, 4>> SemaQuery::writtenElements(Expr const& initializer)
  {
    auto const* expression = initializer.IgnoreImplicit();

    if (auto const* construct = dyn_cast<CXXConstructExpr>(expression); construct != nullptr)
    {
      return construct->isStdInitListInitialization()
               ? writtenElements(*construct->getArg(0))
               : writtenArguments({construct->getArgs(), construct->getNumArgs()});
    }

    if (auto const* elements = dyn_cast<CXXStdInitializerListExpr>(expression); elements != nullptr)
    {
      return writtenElements(*elements->getSubExpr());
    }

    if (auto const* list = dyn_cast<InitListExpr>(expression); list != nullptr)
    {
      auto const elements = (list->isSyntacticForm() ? list : list->getSyntacticForm())->inits();
      return writtenArguments(SmallVector<Expr const*, 4>{elements});
    }

    return writtenArguments(expression);
  }

  Expr* SemaQuery::valueOf(QualType type) const
  {
    auto const category = type->isReferenceType() ? VK_LValue : VK_PRValue;
    // The AST owns its nodes.
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    return new (_sema.Context) OpaqueValueExpr{SourceLocation{}, type.getNonReferenceType(), category};
  }

  Expr* SemaQuery::rangesObject(StringRef name)
  {
    auto const find = [this](DeclContext* space, StringRef member) -> NamedDecl*
    {
      auto found = LookupResult{_sema, &_sema.Context.Idents.get(member), SourceLocation{}, Sema::LookupOrdinaryName};
      found.suppressDiagnostics();
      return space != nullptr && _sema.LookupQualifiedName(found, space) ? found.getAsSingle<NamedDecl>() : nullptr;
    };

    auto* declaration = find(dyn_cast_or_null<NamespaceDecl>(find(_sema.getStdNamespace(), "ranges")), name);

    if (auto* object = dyn_cast_or_null<VarDecl>(declaration); object != nullptr)
    {
      return _sema.BuildDeclRefExpr(object, object->getType().getNonReferenceType(), VK_LValue, SourceLocation{});
    }

    auto const* record = dyn_cast_or_null<CXXRecordDecl>(declaration);
    return record != nullptr ? valueOf(_sema.Context.getCanonicalTagType(record)) : nullptr;
  }
} // namespace clang::tidy::aobus
