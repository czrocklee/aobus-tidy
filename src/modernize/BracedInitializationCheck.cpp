// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "BracedInitializationCheck.h"

#include "InitializationHelpers.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/Token.h>

#include <optional>
#include <string>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    bool isUnsafeDependentTarget(QualType type)
    {
      auto const* record = sourceKnownRecord(type);

      if (record == nullptr)
      {
        return type->isDependentType();
      }

      return !record->hasDefinition() || hasInitializerListConstructor(*record);
    }

    // That check suggests a literal suffix, but only for automatic variables.
    bool isHandledByLocalStyleCheck(VarDecl const* var, Expr const* initializer)
    {
      auto const* construct = dyn_cast<CXXConstructExpr>(initializer);

      if (construct == nullptr || construct->getNumArgs() == 0 || !var->hasLocalStorage() ||
          !isa<StringLiteral>(construct->getArg(0)->IgnoreImplicit()))
      {
        return false;
      }

      auto const* record = var->getType().getCanonicalType()->getAsCXXRecordDecl();
      return record != nullptr && record->isInStdNamespace() &&
             (record->getName() == "basic_string" || record->getName() == "basic_string_view");
    }

    struct BraceTarget final
    {
      SourceLocation lParen;
      SourceLocation rParen;
      std::string name;
    };

    std::optional<BraceTarget> analyzeCtorInit(CXXCtorInitializer const* init, ASTContext const& context)
    {
      auto const* member = init->getAnyMember();
      auto const* typeInfo = init->getTypeSourceInfo();

      if ((member == nullptr && typeInfo == nullptr) || init->getInit() == nullptr)
      {
        return std::nullopt;
      }

      QualType const type = member != nullptr ? member->getType() : typeInfo->getType();
      auto const* expression = init->getInit()->IgnoreImplicit();

      // A dependent initializer has no selected constructor yet. Inspect the target
      // declared in the template, not the overload chosen by one instantiation.
      if (auto const* parens = dyn_cast<ParenListExpr>(expression); parens != nullptr && parens->getNumExprs() != 0)
      {
        if (isUnsafeDependentTarget(type) || canNarrowInTemplate(type, *parens, context))
        {
          return std::nullopt;
        }
      }
      else if (type->isDependentType() ? sourceKnownRecord(type) != nullptr && isUnsafeDependentTarget(type)
                                       : !canUseBraces(type, *init->getInit(), context))
      {
        return std::nullopt;
      }

      return BraceTarget{
        .lParen = init->getLParenLoc(),
        .rParen = init->getRParenLoc(),
        .name = member != nullptr ? member->getNameAsString() : type.getAsString(context.getPrintingPolicy()),
      };
    }

    // Only a class type can select a constructor. Other casts can even change their category or be void.
    std::optional<BraceTarget> analyzeFunctionalCast(CXXFunctionalCastExpr const* cast, ASTContext const& context)
    {
      QualType const type = cast->getTypeAsWritten();

      if (cast->isListInitialization() || type->isReferenceType() || !cast->getType()->isRecordType() ||
          !canUseBraces(cast->getTypeInfoAsWritten()->getType(), *cast->getSubExpr(), context))
      {
        return std::nullopt;
      }

      return BraceTarget{
        .lParen = cast->getLParenLoc(),
        .rParen = cast->getRParenLoc(),
        .name = cast->getType().getAsString(),
      };
    }

    std::optional<BraceTarget> analyzeTempObject(CXXTemporaryObjectExpr const* temp, ASTContext const& context)
    {
      if (!canUseBraces(temp->getTypeSourceInfo()->getType(), *temp, context))
      {
        return std::nullopt;
      }

      auto const range = temp->getParenOrBraceRange();
      return BraceTarget{
        .lParen = range.getBegin(),
        .rParen = range.getEnd(),
        .name = temp->getConstructor()->getParent()->getNameAsString(),
      };
    }

    std::optional<BraceTarget> analyzeNewExpr(CXXNewExpr const* expression, ASTContext const& context)
    {
      if (auto const* initializer = expression->getInitializer();
          initializer == nullptr || expression->isArray() || !expression->getAllocatedType()->isRecordType() ||
          !canUseBraces(expression->getAllocatedTypeSourceInfo()->getType(), *initializer, context))
      {
        return std::nullopt;
      }

      auto const range = expression->getDirectInitRange();
      return BraceTarget{
        .lParen = range.getBegin(),
        .rParen = range.getEnd(),
        .name = expression->getAllocatedType().getAsString(),
      };
    }

    std::optional<BraceTarget> analyzeVarDecl(VarDecl const* var, ASTContext const& context)
    {
      // The matcher also finds the initializer of another redeclaration.
      if (!var->hasInit())
      {
        return std::nullopt;
      }

      auto const* initializer = var->getInit()->IgnoreImplicit();

      if (auto const* typeInfo = var->getTypeSourceInfo();
          typeInfo == nullptr || !var->getType()->isRecordType() || var->getInitStyle() == VarDecl::CInit ||
          var->getInitStyle() == VarDecl::ListInit || isHandledByLocalStyleCheck(var, initializer) ||
          !canUseBraces(typeInfo->getType(), *var->getInit(), context))
      {
        return std::nullopt;
      }

      auto const* construct = dyn_cast<CXXConstructExpr>(initializer);
      auto const range = construct != nullptr ? construct->getParenOrBraceRange() : initializer->getSourceRange();
      return BraceTarget{.lParen = range.getBegin(), .rParen = range.getEnd(), .name = var->getNameAsString()};
    }
  } // namespace

  void BracedInitializationCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(
      traverse(TK_IgnoreUnlessSpelledInSource, cxxCtorInitializer(isWritten()).bind("ctor_init")), this);

    // A safe instantiation of T(a, b) says nothing about the other choices of T.
    auto const inSource = unless(isInTemplateInstantiation());
    finder->addMatcher(cxxTemporaryObjectExpr(unless(isListInitialization()), inSource).bind("temp_obj"), this);
    finder->addMatcher(cxxFunctionalCastExpr(inSource).bind("func_cast"), this);
    finder->addMatcher(cxxNewExpr(inSource).bind("new_expr"), this);
    finder->addMatcher(
      varDecl(unless(isImplicit()), unless(parmVarDecl()), hasInitializer(expr()), unless(isInstantiated()))
        .bind("var_decl"),
      this);
  }

  void BracedInitializationCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto optTarget = std::optional<BraceTarget>{};

    if (auto const* init = result.Nodes.getNodeAs<CXXCtorInitializer>("ctor_init"); init != nullptr)
    {
      optTarget = analyzeCtorInit(init, *result.Context);
    }
    else if (auto const* cast = result.Nodes.getNodeAs<CXXFunctionalCastExpr>("func_cast"); cast != nullptr)
    {
      optTarget = analyzeFunctionalCast(cast, *result.Context);
    }
    else if (auto const* temp = result.Nodes.getNodeAs<CXXTemporaryObjectExpr>("temp_obj"); temp != nullptr)
    {
      optTarget = analyzeTempObject(temp, *result.Context);
    }
    else if (auto const* allocation = result.Nodes.getNodeAs<CXXNewExpr>("new_expr"); allocation != nullptr)
    {
      optTarget = analyzeNewExpr(allocation, *result.Context);
    }
    else if (auto const* var = result.Nodes.getNodeAs<VarDecl>("var_decl"); var != nullptr)
    {
      optTarget = analyzeVarDecl(var, *result.Context);
    }

    if (!optTarget || optTarget->lParen.isInvalid() || optTarget->rParen.isInvalid())
    {
      return;
    }

    // The caller may not control both delimiters when a macro supplies one of them.
    if (optTarget->lParen.isMacroID() || optTarget->rParen.isMacroID())
    {
      return;
    }

    if (auto opening = Token{};
        Lexer::getRawToken(optTarget->lParen, opening, sm, getLangOpts()) || !opening.is(tok::l_paren))
    {
      return;
    }

    diag(optTarget->lParen, "use brace initialization '%0{...}' instead of parentheses") << optTarget->name;
  }
} // namespace clang::tidy::aobus
