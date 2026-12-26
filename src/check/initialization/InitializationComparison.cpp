// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "InitializationComparison.h"

#include "InitializerSyntax.h"
#include "analysis/Equivalence.h"
#include "analysis/SemaQuery.h"

#include <clang/AST/APValue.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/TemplateName.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Sema/Initialization.h>
#include <clang/Sema/Overload.h>
#include <clang/Sema/Ownership.h>
#include <clang/Sema/Sema.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>

#include <cstdint>
#include <optional>

namespace clang::tidy::aobus
{
  namespace
  {
    enum class Syntax : std::uint8_t
    {
      Parentheses,
      Braces,
      Copy,
      CopyBraces,
    };

    struct Initialization final
    {
      InitializedEntity entity;
      // As written, so it can still contain a class template whose arguments Clang deduced.
      QualType type;
      Expr const* initializer = nullptr;
      Syntax syntax = Syntax::Parentheses;
      // In a template, Clang can leave T(x) as it is, even if only the value of x depends on a parameter.
      bool isAnalyzed = true;
    };

    // Clang omits the copy in C x(C{}), so that the initializer of x is the temporary C{}.
    bool isElidedCopy(DynTypedNode const& node, Expr const& initializer)
    {
      return node.get<CXXTemporaryObjectExpr>() == nullptr && isa<CXXTemporaryObjectExpr>(initializer.IgnoreImplicit());
    }

    bool isListInitializer(Expr const& initializer)
    {
      auto const* construct = dyn_cast<CXXConstructExpr>(&initializer);
      return isa<InitListExpr>(initializer) ||
             (construct != nullptr && construct->isListInitialization() && !isa<CXXTemporaryObjectExpr>(construct));
    }

    Syntax syntaxOf(VarDecl const& var)
    {
      if (var.getInitStyle() == VarDecl::ListInit)
      {
        return Syntax::Braces;
      }

      if (var.getInitStyle() != VarDecl::CInit)
      {
        return Syntax::Parentheses;
      }

      return isListInitializer(*var.getInit()->IgnoreImplicit()) ? Syntax::CopyBraces : Syntax::Copy;
    }

    std::optional<InitializedEntity> describeBase(CXXRecordDecl const& record, QualType type, ASTContext& context)
    {
      auto const isSame = [type](CXXBaseSpecifier const& base)
      { return ASTContext::hasSameUnqualifiedType(base.getType(), type); };

      if (auto const* base = llvm::find_if(record.bases(), isSame); base != record.bases_end())
      {
        return InitializedEntity::InitializeBase(context, base, false);
      }

      if (auto const* base = llvm::find_if(record.vbases(), isSame); base != record.vbases_end())
      {
        return InitializedEntity::InitializeBase(context, base, true);
      }

      return std::nullopt;
    }

    std::optional<InitializedEntity> describeEntity(CXXCtorInitializer const& init, ASTContext& context)
    {
      if (auto const* member = init.getAnyMember(); member != nullptr)
      {
        return InitializedEntity::InitializeTemporary(member->getType());
      }

      auto const type = init.getTypeSourceInfo()->getType();

      if (init.isDelegatingInitializer())
      {
        return InitializedEntity::InitializeDelegation(type);
      }

      auto const parents = context.getParents(*init.getInit());
      auto const* constructor = parents.empty() ? nullptr : parents[0].get<CXXConstructorDecl>();
      return constructor != nullptr ? describeBase(*constructor->getParent(), type, context) : std::nullopt;
    }

    std::optional<Initialization> describe(DynTypedNode const& node, ASTContext& context)
    {
      auto const inBraces = [](bool isBraced) { return isBraced ? Syntax::Braces : Syntax::Parentheses; };

      if (auto const* init = node.get<CXXCtorInitializer>(); init != nullptr && init->getInit() != nullptr)
      {
        return describeEntity(*init, context)
          .transform(
            [&](InitializedEntity const& entity)
            {
              return Initialization{
                .entity = entity,
                .type = entity.getType(),
                .initializer = init->getInit(),
                .syntax = inBraces(isListInitializer(*init->getInit()->IgnoreImplicit())),
                .isAnalyzed = !isa<ParenListExpr>(init->getInit()->IgnoreImplicit()),
              };
            });
      }

      if (auto const* allocation = node.get<CXXNewExpr>(); allocation != nullptr)
      {
        // Unlike a temporary, the object does not need a destructor.
        auto const type = allocation->getAllocatedType().getUnqualifiedType();
        return Initialization{
          .entity = InitializedEntity::InitializeNew(
            allocation->getBeginLoc(), type, InitializedEntity::NewArrayKind::KnownLength),
          .type = allocation->getAllocatedTypeSourceInfo()->getType(),
          .initializer = allocation->getInitializer(),
          .syntax = inBraces(allocation->getInitializationStyle() == CXXNewInitializationStyle::Braces),
          .isAnalyzed = !isa_and_present<ParenListExpr>(allocation->getInitializer()),
        };
      }

      auto const object = [](TypeSourceInfo const* info, QualType type, Expr const* initializer, Syntax syntax)
      {
        return Initialization{
          .entity = InitializedEntity::InitializeTemporary(type.getUnqualifiedType()),
          .type = info != nullptr ? info->getType() : type,
          .initializer = initializer,
          .syntax = syntax,
          .isAnalyzed = initializer == nullptr || !isa<ParenListExpr>(initializer->IgnoreImplicit()),
        };
      };

      if (auto const* var = node.get<VarDecl>(); var != nullptr && var->getInit() != nullptr)
      {
        return object(var->getTypeSourceInfo(), var->getType(), var->getInit(), syntaxOf(*var));
      }

      if (auto const* cast = node.get<CXXFunctionalCastExpr>(); cast != nullptr)
      {
        auto initialization = object(
          cast->getTypeInfoAsWritten(), cast->getType(), cast->getSubExpr(), inBraces(cast->isListInitialization()));
        initialization.isAnalyzed = cast->getCastKind() != CK_Dependent;
        return initialization;
      }

      if (auto const* temporary = node.get<CXXTemporaryObjectExpr>(); temporary != nullptr)
      {
        return object(
          temporary->getTypeSourceInfo(), temporary->getType(), temporary, inBraces(temporary->isListInitialization()));
      }

      return std::nullopt;
    }

    // Clang analyzes at the end of the translation unit and would also use guides that are declared later.
    bool hasLaterGuide(TemplateName name, SourceLocation location, ASTContext const& context)
    {
      auto* declaration = name.getAsTemplateDecl();

      if (auto const* alias = dyn_cast_or_null<TypeAliasTemplateDecl>(declaration); alias != nullptr)
      {
        auto const* pattern = alias->getTemplatedDecl()->getUnderlyingType()->getAs<TemplateSpecializationType>();
        return pattern == nullptr || hasLaterGuide(pattern->getTemplateName(), location, context);
      }

      return declaration == nullptr ||
             llvm::any_of(declaration->getDeclContext()->getRedeclContext()->lookup(
                            context.DeclarationNames.getCXXDeductionGuideName(declaration)),
                          [&](NamedDecl const* guide)
                          {
                            return !guide->isImplicit() &&
                                   context.getSourceManager().isBeforeInTranslationUnit(location, guide->getLocation());
                          });
    }

    // The template in a type such as C or C<T>, if Clang would have to deduce its arguments in the given form.
    std::optional<TemplateName> templateToDeduce(QualType type, InitializationForm form)
    {
      if (auto const* deduced = dyn_cast_or_null<DeducedTemplateSpecializationType>(type->getContainedDeducedType());
          deduced != nullptr)
      {
        return deduced->getTemplateName();
      }

      auto const* specialization = type->getAs<TemplateSpecializationType>();
      return form == InitializationForm::DeducedType && specialization != nullptr
               ? std::optional{specialization->getTemplateName()}
               : std::nullopt;
    }

    // Rebuilds an initialization of the same entity.
    class Builder final
    {
    public:
      Builder(Sema& sema, Initialization const& initialization, ArrayRef<Expr*> arguments)
        : _sema{sema}
        , _initialization{initialization}
        , _arguments(arguments.begin(), arguments.end())
        , _location{initialization.initializer->getExprLoc()}
      {
      }

      // Null if Clang rejects it or deduces another type.
      Expr const* build(Syntax syntax, InitializationForm form)
      {
        auto arguments = _arguments;

        if (syntax == Syntax::Braces || syntax == Syntax::CopyBraces)
        {
          arguments = {_sema.ActOnInitList(_location, _arguments, _location).get()};

          if (arguments.front() == nullptr)
          {
            return nullptr;
          }
        }

        auto const& entity = _initialization.entity;
        auto const kind = kindFor(syntax);

        if (auto const optTemplate = templateToDeduce(_initialization.type, form);
            optTemplate && !canDeduceSameType(*optTemplate, kind, arguments))
        {
          return nullptr;
        }

        auto sequence = InitializationSequence{_sema, entity, kind, arguments};
        return sequence.Failed() ? nullptr : sequence.Perform(_sema, entity, kind, arguments).get();
      }

    private:
      InitializationKind kindFor(Syntax syntax) const
      {
        switch (syntax)
        {
          case Syntax::Parentheses: return InitializationKind::CreateDirect(_location, _location, _location);
          case Syntax::Braces: return InitializationKind::CreateDirectList(_location);
          case Syntax::Copy:
          case Syntax::CopyBraces: break;
        }

        return InitializationKind::CreateCopy(_location, _location);
      }

      bool canDeduceSameType(TemplateName name, InitializationKind const& kind, MultiExprArg arguments)
      {
        auto const& context = _sema.getASTContext();

        if (hasLaterGuide(name, _location, context))
        {
          return false;
        }

        auto const undeduced =
          context.getDeducedTemplateSpecializationType(DeducedKind::Undeduced, {}, ElaboratedTypeKeyword::None, name);
        auto const deduced = _sema.DeduceTemplateSpecializationFromInitializer(
          context.getTrivialTypeSourceInfo(undeduced, _location), _initialization.entity, kind, arguments);
        return !deduced.isNull() && ASTContext::hasSameUnqualifiedType(deduced, _initialization.entity.getType());
      }

      Sema& _sema;
      Initialization const& _initialization;
      SmallVector<Expr*, 4> _arguments;
      SourceLocation _location;
    };

    // Finds a conversion that braces reject for some value, if the value depends on a template parameter. GCC also
    // rejects one before the conversion to a class, as in C{1.5} for C(X) and X(int).
    class NarrowingVisitor final : public RecursiveASTVisitor<NarrowingVisitor>
    {
    public:
      NarrowingVisitor(Sema& sema, ArrayRef<Expr*> arguments)
        : _sema{sema}, _arguments{arguments}
      {
      }

      bool shouldVisitImplicitCode() const { return true; }

      bool TraverseStmt(Stmt* statement)
      {
        return isa_and_present<CXXDefaultArgExpr, CXXDefaultInitExpr>(statement) ||
               llvm::is_contained(_arguments, statement) || RecursiveASTVisitor::TraverseStmt(statement);
      }

      bool VisitImplicitCastExpr(ImplicitCastExpr* cast)
      {
        auto* source = cast->getSubExpr();

        if (!cast->getType()->isArithmeticType())
        {
          return true;
        }

        auto const conversion =
          _sema.TryImplicitConversion(source, cast->getType(), false, Sema::AllowedExplicit::None, false, false, false);

        if (!conversion.isStandard())
        {
          return false;
        }

        auto value = APValue{};
        auto type = QualType{};
        // The union is the interface of Clang.
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
        auto const narrowing = conversion.Standard.getNarrowingKind(_sema.getASTContext(), source, value, type);
        return narrowing == NK_Not_Narrowing;
      }

    private:
      Sema& _sema;
      ArrayRef<Expr*> _arguments;
    };

    bool canNarrow(Sema& sema, Expr const& initialization, ArrayRef<Expr*> arguments)
    {
      // The visitor takes a mutable expression, but does not change it.
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
      return !NarrowingVisitor{sema, arguments}.TraverseStmt(const_cast<Expr*>(&initialization));
    }

    std::optional<SmallVector<Expr*, 4>> originalArguments(SemaQuery& query,
                                                           DynTypedNode const& node,
                                                           Expr const& initializer,
                                                           Syntax syntax)
    {
      if (isElidedCopy(node, initializer))
      {
        return query.writtenArguments(&initializer);
      }

      switch (syntax)
      {
        case Syntax::Parentheses: return query.writtenArguments(initializationArguments(initializer));
        case Syntax::Copy: return query.writtenArguments(&initializer);
        case Syntax::Braces:
        case Syntax::CopyBraces: break;
      }

      return query.writtenElements(initializer);
    }

    Syntax syntaxFor(InitializationForm form, Syntax original)
    {
      switch (form)
      {
        case InitializationForm::Braces: return Syntax::Braces;
        case InitializationForm::Parentheses: return Syntax::Parentheses;
        case InitializationForm::DeducedType: break;
      }

      return original;
    }
  } // namespace

  SmallVector<Expr const*, 2> initializationArguments(Expr const& initializer)
  {
    auto const* expression = initializer.IgnoreImplicit();

    if (auto const* construct = dyn_cast<CXXConstructExpr>(expression); construct != nullptr)
    {
      auto arguments = SmallVector<Expr const*, 2>{construct->arguments()};
      arguments.erase(
        llvm::find_if(arguments, [](Expr const* argument) { return argument->isDefaultArgument(); }), arguments.end());
      return arguments;
    }

    if (auto const* list = dyn_cast<CXXParenListInitExpr>(expression); list != nullptr)
    {
      return SmallVector<Expr const*, 2>{list->getUserSpecifiedInitExprs()};
    }

    if (auto const* list = dyn_cast<ParenListExpr>(expression); list != nullptr)
    {
      return SmallVector<Expr const*, 2>{list->exprs()};
    }

    return isa<ImplicitValueInitExpr, CXXScalarValueInitExpr>(expression) ? SmallVector<Expr const*, 2>{}
                                                                          : SmallVector<Expr const*, 2>{expression};
  }

  Equivalence compareInitialization(DynTypedNode const& initialization, InitializationForm form, ASTContext& context)
  {
    auto const optInitialization = describe(initialization, context);
    auto* sema = semaFor(context);

    if (!optInitialization || sema == nullptr || optInitialization->initializer == nullptr ||
        optInitialization->type->isDependentType() || optInitialization->initializer->isTypeDependent())
    {
      return Equivalence::Unknown;
    }

    auto const& [entity, type, initializer, syntax, isAnalyzed] = *optInitialization;
    auto query = SemaQuery{*sema, DynTypedNode::create(*initializer)};
    auto optArguments = originalArguments(query, initialization, *initializer, syntax);

    if (!optArguments)
    {
      return Equivalence::Unknown;
    }

    auto builder = Builder{*sema, *optInitialization, *optArguments};
    auto const* before = isAnalyzed ? initializer : builder.build(syntax, InitializationForm::Parentheses);
    auto const* after = builder.build(syntaxFor(form, syntax), form);

    if (before == nullptr || after == nullptr || query.hasFailed() || !isEquivalent(*before, *after))
    {
      return Equivalence::Different;
    }

    bool const addsBraces =
      form == InitializationForm::Braces && syntax != Syntax::Braces && syntax != Syntax::CopyBraces;

    if (addsBraces)
    {
      // A parenthesized aggregate already initializes its elements in order. For an elided copy, the delimiters
      // surround just the temporary, not the arguments of its constructor.
      auto const* call = dyn_cast<CXXConstructExpr>(before->IgnoreImplicit());

      if ((call != nullptr && !isElidedCopy(initialization, *initializer) && canChangeArgumentOrder(*call, context)) ||
          canNarrow(*sema, *after, *optArguments))
      {
        return Equivalence::Unknown;
      }
    }

    return Equivalence::Same;
  }
} // namespace clang::tidy::aobus
