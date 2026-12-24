// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "BracedInitializationCheck.h"

#include "InitializationHelpers.h"

#include <clang/AST/ASTContext.h>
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
#include <llvm/ADT/StringSwitch.h>

#include <optional>
#include <string>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    bool isAmbiguousContainer(QualType type)
    {
      if (type.isNull())
      {
        return false;
      }

      auto const* record = type.getCanonicalType()->getAsCXXRecordDecl();

      if (record == nullptr || !record->isInStdNamespace())
      {
        return false;
      }

      StringRef name = record->getName();

      if (name.empty())
      {
        if (auto const* spec = dyn_cast<ClassTemplateSpecializationDecl>(record); spec != nullptr)
        {
          name = spec->getSpecializedTemplate()->getName();
        }
      }

      return llvm::StringSwitch<bool>{name}
        .Cases({"vector", "deque", "list", "forward_list"}, true)
        .Cases({"basic_string", "string"}, true)
        .Default(false);
    }

    bool isDangerousInitialization(QualType type, CXXConstructExpr const* construct)
    {
      if (construct == nullptr)
      {
        return false;
      }

      if (!isAmbiguousContainer(type))
      {
        return hasInitializerListConstructor(*construct->getConstructor()->getParent());
      }

      if (construct->getNumArgs() == 0 || construct->getArg(0)->isDefaultArgument())
      {
        return false;
      }

      // Keep implicit conversions: even a class argument can select the size_type overload.
      return construct->getArg(0)->getType()->isIntegerType() ||
             (construct->getNumArgs() > 1 && !construct->getArg(1)->isDefaultArgument());
    }

    bool isScalarType(QualType type)
    {
      if (type.isNull())
      {
        return false;
      }

      QualType const canon = type.getCanonicalType();
      return canon->isArithmeticType() || canon->isAnyCharacterType() || canon->isPointerType() ||
             canon->isEnumeralType();
    }

    bool isHandledByLocalStyleCheck(VarDecl const* var, CXXConstructExpr const* construct)
    {
      if (isScalarType(var->getType()))
      {
        return true;
      }

      if (construct->getNumArgs() == 0 || !isa<StringLiteral>(construct->getArg(0)->IgnoreImplicit()))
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

    std::optional<BraceTarget> analyzeCtorInit(CXXCtorInitializer const* init)
    {
      auto optTarget = BraceTarget{.lParen = init->getLParenLoc(), .rParen = init->getRParenLoc(), .name = ""};

      if (auto const* member = init->getMember(); member != nullptr)
      {
        optTarget.name = member->getNameAsString();
      }
      else if (auto const* base = init->getBaseClass(); base != nullptr)
      {
        if (auto const* record = base->getAsCXXRecordDecl(); record != nullptr)
        {
          optTarget.name = record->getNameAsString();
        }
        else if (auto const* type = base->getAs<TypedefType>(); type != nullptr)
        {
          optTarget.name = type->getDecl()->getNameAsString();
        }
      }

      auto const* expression = init->getInit();

      if (auto const* construct =
            expression != nullptr ? dyn_cast<CXXConstructExpr>(expression->IgnoreImplicit()) : nullptr;
          construct != nullptr)
      {
        QualType const initType =
          init->getTypeSourceInfo() != nullptr ? init->getTypeSourceInfo()->getType() : construct->getType();

        if (isDangerousInitialization(initType, construct))
        {
          return std::nullopt;
        }
      }

      return optTarget;
    }

    std::optional<BraceTarget> analyzeFunctionalCast(CXXFunctionalCastExpr const* cast)
    {
      if (isScalarType(cast->getType()))
      {
        return std::nullopt;
      }

      if (auto const* construct = dyn_cast<CXXConstructExpr>(cast->getSubExpr()->IgnoreImplicit());
          isDangerousInitialization(cast->getType(), construct))
      {
        return std::nullopt;
      }

      return BraceTarget{
        .lParen = cast->getLParenLoc(),
        .rParen = cast->getRParenLoc(),
        .name = cast->getType().getAsString(),
      };
    }

    std::optional<BraceTarget> analyzeTempObject(CXXTemporaryObjectExpr const* temp)
    {
      if (isScalarType(temp->getType()) || isDangerousInitialization(temp->getType(), temp))
      {
        return std::nullopt;
      }

      auto const range = temp->getParenOrBraceRange();
      auto optTarget = BraceTarget{.lParen = range.getBegin(), .rParen = range.getEnd(), .name = ""};

      if (auto const* ctor = temp->getConstructor(); ctor != nullptr)
      {
        optTarget.name = ctor->getParent()->getNameAsString();
      }

      return optTarget;
    }

    std::optional<BraceTarget> analyzeNewExpr(MatchFinder::MatchResult const& result)
    {
      auto const* construct = result.Nodes.getNodeAs<CXXConstructExpr>("new_construct");

      if (construct == nullptr || isDangerousInitialization(construct->getType(), construct))
      {
        return std::nullopt;
      }

      auto const range = construct->getParenOrBraceRange();
      return BraceTarget{
        .lParen = range.getBegin(),
        .rParen = range.getEnd(),
        .name = construct->getType().getAsString(),
      };
    }

    std::optional<BraceTarget> analyzeVarDecl(VarDecl const* var, MatchFinder::MatchResult const& result)
    {
      auto const* construct = result.Nodes.getNodeAs<CXXConstructExpr>("var_construct");

      if (construct == nullptr || isDangerousInitialization(var->getType(), construct) ||
          isHandledByLocalStyleCheck(var, construct))
      {
        return std::nullopt;
      }

      if (var->getInitStyle() != VarDecl::CallInit)
      {
        return std::nullopt;
      }

      auto const range = construct->getParenOrBraceRange();
      return BraceTarget{.lParen = range.getBegin(), .rParen = range.getEnd(), .name = var->getNameAsString()};
    }
  } // namespace

  void BracedInitializationCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(cxxCtorInitializer(isWritten()).bind("ctor_init"), this);
    finder->addMatcher(cxxTemporaryObjectExpr(unless(isListInitialization())).bind("temp_obj"), this);
    finder->addMatcher(cxxFunctionalCastExpr(unless(hasDescendant(initListExpr()))).bind("func_cast"), this);
    finder->addMatcher(
      cxxNewExpr(has(cxxConstructExpr(unless(isListInitialization())).bind("new_construct"))).bind("new_expr"), this);
    finder->addMatcher(varDecl(unless(isImplicit()),
                               unless(parmVarDecl()),
                               hasInitializer(cxxConstructExpr(unless(isListInitialization())).bind("var_construct")))
                         .bind("var_decl"),
                       this);
  }

  void BracedInitializationCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto optTarget = std::optional<BraceTarget>{};

    if (auto const* init = result.Nodes.getNodeAs<CXXCtorInitializer>("ctor_init"); init != nullptr)
    {
      optTarget = analyzeCtorInit(init);
    }
    else if (auto const* cast = result.Nodes.getNodeAs<CXXFunctionalCastExpr>("func_cast"); cast != nullptr)
    {
      optTarget = analyzeFunctionalCast(cast);
    }
    else if (auto const* temp = result.Nodes.getNodeAs<CXXTemporaryObjectExpr>("temp_obj"); temp != nullptr)
    {
      optTarget = analyzeTempObject(temp);
    }
    else if (result.Nodes.getNodeAs<CXXNewExpr>("new_expr") != nullptr)
    {
      optTarget = analyzeNewExpr(result);
    }
    else if (auto const* var = result.Nodes.getNodeAs<VarDecl>("var_decl"); var != nullptr)
    {
      optTarget = analyzeVarDecl(var, result);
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
