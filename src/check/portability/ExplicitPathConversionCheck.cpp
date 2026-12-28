// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#include "ExplicitPathConversionCheck.h"

#include "analysis/QualifiedNames.h"
#include "analysis/ValueTypes.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/Matchers.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/DeclarationName.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/OperatorKinds.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringExtras.h>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    AST_MATCHER(Expr, isUnevaluatedOperand)
    {
      auto const unevaluated = matchers::hasUnevaluatedContext();
      auto pending = SmallVector<DynTypedNode, 4>{DynTypedNode::create(Node)};

      while (!pending.empty())
      {
        auto const child = pending.pop_back_val();

        for (auto const& parent : Finder->getASTContext().getParents(child))
        {
          // A lambda body runs when called. Its capture initializers belong to the enclosing expression.
          if (auto const* lambda = parent.get<LambdaExpr>();
              parent.get<FunctionDecl>() != nullptr || (lambda != nullptr && lambda->getBody() == child.get<Stmt>()))
          {
            continue;
          }

          if (auto const* expression = parent.get<Expr>();
              parent.get<DecltypeTypeLoc>() != nullptr ||
              (expression != nullptr && unevaluated.matches(*expression, Finder, Builder)))
          {
            return true;
          }

          pending.push_back(parent);
        }
      }

      return false;
    }

    bool hasCharTemplateArgument(QualType type, ASTContext const& context)
    {
      auto const* record = type.getCanonicalType()->getAsCXXRecordDecl();
      auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(record);

      if (specialization == nullptr)
      {
        return false;
      }

      auto const argument = typeArgumentAt(specialization->getTemplateArgs().asArray(), 0);
      return !argument.isNull() && ASTContext::hasSameType(argument, context.CharTy);
    }

    // A name in the iterator hides names in its bases. Don't guess between different inherited declarations.
    DeclContextLookupResult iteratorMembers(CXXRecordDecl const& record, DeclarationName name)
    {
      auto found = record.lookup(name);

      if (!found.empty())
      {
        return found;
      }

      for (auto const& base : record.bases())
      {
        auto const* parent = base.getType()->isDependentType() ? nullptr : base.getType()->getAsCXXRecordDecl();

        if (parent == nullptr || !parent->hasDefinition())
        {
          continue;
        }

        auto const inherited = iteratorMembers(*parent->getDefinition(), name);

        if (inherited.empty())
        {
          continue;
        }

        if (!found.empty() && found.front() != inherited.front())
        {
          return {};
        }

        found = inherited;
      }

      return found;
    }

    // What an iterator refers to, or null for other types.
    QualType iteratedType(QualType type)
    {
      auto const* record = type->getAsCXXRecordDecl();

      if (record == nullptr || !record->hasDefinition())
      {
        return {};
      }

      auto const name = record->getASTContext().DeclarationNames.getCXXOperatorName(OO_Star);

      for (auto const* declaration : iteratorMembers(*record, name))
      {
        if (auto const* method = dyn_cast<CXXMethodDecl>(declaration->getUnderlyingDecl());
            method != nullptr && method->getNumNonObjectParams() == 0)
        {
          // The operator can return a proxy; prefer the iterator's value_type, including an inherited alias.
          auto const members = iteratorMembers(*record, &record->getASTContext().Idents.get("value_type"));
          auto const* alias =
            members.isSingleResult() ? dyn_cast<TypedefNameDecl>(members.front()->getUnderlyingDecl()) : nullptr;
          return alias != nullptr ? alias->getUnderlyingType() : method->getReturnType().getNonReferenceType();
        }
      }

      return {};
    }

    bool isNarrowText(QualType type, ASTContext const& context)
    {
      type = type.getNonReferenceType().getCanonicalType().getUnqualifiedType();
      auto element = QualType{};

      if (auto const* pointer = type->getAs<PointerType>(); pointer != nullptr)
      {
        element = pointer->getPointeeType();
      }
      else if (auto const* array = context.getAsArrayType(type); array != nullptr)
      {
        element = array->getElementType();
      }
      else
      {
        element = iteratedType(type);
      }

      return element.isNull() ? hasCharTemplateArgument(type, context)
                              : ASTContext::hasSameUnqualifiedType(element, context.CharTy);
    }

    bool isPath(QualType type)
    {
      auto const* record = type->getAsCXXRecordDecl();
      return record != nullptr && hasQualifiedName(*record, "std::filesystem::path");
    }

    // Whether the class converts to and from a text without a change.
    bool isStandardText(CXXRecordDecl const& record)
    {
      return record.isInStdNamespace() || hasQualifiedName(record, "std::filesystem::path");
    }

    // Strips copies and conversions such as std::string{text}, but not std::string{text, size}.
    // Other classes can convert to any text.
    Expr const* textSource(Expr const* source)
    {
      while (true)
      {
        source = source->IgnoreImplicit()->IgnoreParens();

        if (auto const* cast = dyn_cast<CXXFunctionalCastExpr>(source); cast != nullptr)
        {
          source = cast->getSubExpr();
        }
        else if (auto const* list = dyn_cast<InitListExpr>(source);
                 list != nullptr && list->getNumInits() == 1 &&
                 (!list->getType()->isRecordType() ||
                  ASTContext::hasSameUnqualifiedType(list->getType(), list->getInit(0)->getType())))
        {
          source = list->getInit(0);
        }
        else if (auto const* construction = dyn_cast<CXXConstructExpr>(source);
                 construction != nullptr && isStandardText(*construction->getConstructor()->getParent()) &&
                 construction->getNumArgs() != 0 &&
                 (construction->getNumArgs() == 1 || construction->getArg(1)->isDefaultArgument()))
        {
          source = construction->getArg(0);
        }
        else if (auto const* conversion = dyn_cast<CXXMemberCallExpr>(source);
                 conversion != nullptr && isa_and_nonnull<CXXConversionDecl>(conversion->getMethodDecl()) &&
                 isStandardText(*conversion->getMethodDecl()->getParent()))
        {
          source = conversion->getImplicitObjectArgument();
        }
        else
        {
          return source;
        }
      }
    }

    // Whether each variable that occurs in a text is ASCII. An unfinished one is not.
    using AsciiVariables = llvm::SmallDenseMap<VarDecl const*, bool, 4>;

    bool isAsciiText(Expr const* source, AsciiVariables& variables)
    {
      source = textSource(source);

      if (auto const* literal = dyn_cast<StringLiteral>(source); literal != nullptr)
      {
        return llvm::isASCII(literal->getBytes());
      }

      // The standard suffixes s and sv keep the text.
      if (auto const* literal = dyn_cast<UserDefinedLiteral>(source); literal != nullptr)
      {
        return literal->getDirectCallee() != nullptr && literal->getDirectCallee()->isInStdNamespace() &&
               literal->getNumArgs() != 0 && isAsciiText(literal->getArg(0), variables);
      }

      if (auto const* conditional = dyn_cast<AbstractConditionalOperator>(source); conditional != nullptr)
      {
        return isAsciiText(conditional->getTrueExpr(), variables) &&
               isAsciiText(conditional->getFalseExpr(), variables);
      }

      ValueDecl const* declaration = nullptr;

      if (auto const* reference = dyn_cast<DeclRefExpr>(source); reference != nullptr)
      {
        declaration = reference->getDecl();
      }
      else if (auto const* member = dyn_cast<MemberExpr>(source); member != nullptr)
      {
        declaration = member->getMemberDecl();
      }

      // A constant keeps the text of its initializer.
      auto const* variable = dyn_cast_or_null<VarDecl>(declaration);

      if (variable == nullptr || isa<ParmVarDecl>(variable) || !variable->getType().isConstQualified() ||
          variable->getType().isVolatileQualified() || variable->getAnyInitializer() == nullptr)
      {
        return false;
      }

      variable = variable->getCanonicalDecl();

      if (auto const [known, inserted] = variables.try_emplace(variable, false); !inserted)
      {
        return known->second;
      }

      return variables[variable] = isAsciiText(variable->getAnyInitializer(), variables);
    }

    // path::native() and c_str() already have the encoding that a path expects.
    bool isNativeText(Expr const* source)
    {
      source = textSource(source);

      if (isPath(source->getType()))
      {
        return true;
      }

      auto const* call = dyn_cast<CXXMemberCallExpr>(source);
      auto const* method = call != nullptr ? call->getMethodDecl() : nullptr;

      if (method == nullptr || method->getIdentifier() == nullptr)
      {
        return false;
      }

      auto const name = method->getName();

      if (isPath(call->getObjectType()))
      {
        return name == "native" || name == "c_str";
      }

      return method->getParent()->isInStdNamespace() &&
             llvm::is_contained({"c_str", "data", "begin", "end", "cbegin", "cend"}, name) &&
             isNativeText(call->getImplicitObjectArgument());
    }

    // The character conversion of a locale is explicit.
    bool hasLocale(CXXConstructExpr const& construction)
    {
      return llvm::any_of(construction.arguments(),
                          [](Expr const* argument)
                          {
                            auto const* record = argument->getType()->getAsCXXRecordDecl();
                            return record != nullptr && hasQualifiedName(*record, "std::locale");
                          });
    }

    bool hasAmbientEncoding(CXXConstructExpr const& construction, ASTContext const& context)
    {
      if (construction.getNumArgs() == 0 || !isNarrowText(construction.getArg(0)->getType(), context) ||
          hasLocale(construction) || isNativeText(construction.getArg(0)))
      {
        return false;
      }

      auto variables = AsciiVariables{};
      return !isAsciiText(construction.getArg(0), variables);
    }
  } // namespace

  ExplicitPathConversionCheck::ExplicitPathConversionCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _sourceScope{*this, Options}
    , _constructionAdvice{Options.get("ConstructionAdvice", "make the source encoding explicit").str()}
    , _conversionAdvice{
        Options
          .get("ConversionAdvice", "use u8string() or generic_u8string() for UTF-8 text, or native() for native paths")
          .str(),
      }
  {
  }

  void ExplicitPathConversionCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    _sourceScope.storeOptions(Options, options);
    Options.store(options, "ConstructionAdvice", _constructionAdvice);
    Options.store(options, "ConversionAdvice", _conversionAdvice);
  }

  void ExplicitPathConversionCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    auto const path = cxxRecordDecl(hasName("::std::filesystem::path"));
    // A template that depends on the text type serves other types too. What does not depend on it is also in the
    // template itself.
    auto const inSource = allOf(unless(isInTemplateInstantiation()), unless(isUnevaluatedOperand()));
    finder->addMatcher(
      cxxMemberCallExpr(callee(cxxMethodDecl(hasAnyName("string", "generic_string"), ofClass(path))), inSource)
        .bind("pathStringCall"),
      this);
    finder->addMatcher(
      cxxConstructExpr(hasDeclaration(cxxConstructorDecl(ofClass(path))), inSource).bind("pathConstruction"), this);
  }

  void ExplicitPathConversionCheck::check(MatchFinder::MatchResult const& result)
  {
    if (auto const* construction = result.Nodes.getNodeAs<CXXConstructExpr>("pathConstruction");
        construction != nullptr)
    {
      if (hasAmbientEncoding(*construction, *result.Context) &&
          _sourceScope.shouldCheck(*result.SourceManager, construction->getBeginLoc()))
      {
        diag(construction->getBeginLoc(),
             "std::filesystem::path construction from narrow text has an ambient encoding; %0")
          << _constructionAdvice;
      }

      return;
    }

    auto const* call = result.Nodes.getNodeAs<CXXMemberCallExpr>("pathStringCall");

    if (call != nullptr && hasCharTemplateArgument(call->getType(), *result.Context) &&
        _sourceScope.shouldCheck(*result.SourceManager, call->getExprLoc()))
    {
      diag(call->getBeginLoc(), "std::filesystem::path narrow string conversion has an ambient encoding; %0")
        << _conversionAdvice;
    }
  }
} // namespace clang::tidy::aobus
