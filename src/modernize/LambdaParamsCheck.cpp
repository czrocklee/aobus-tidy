// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "LambdaParamsCheck.h"

#include <clang/AST/DeclCXX.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/STLExtras.h>

#include <cstdint>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    AST_MATCHER(LambdaExpr, hasEmptyParameterList)
    {
      auto const* call = Node.getCallOperator();
      return Node.hasExplicitParameters() && call->getNumParams() == 0 && !call->isVariadic() &&
             !call->getTrailingRequiresClause();
    }

    // Behind (), an attribute applies to the function type. Without (), it applies to the call operator.
    // Clang can ignore the first form, so only the tokens show it. A macro can expand to an attribute.
    bool isFollowedByAttribute(SourceLocation loc, SourceManager const& sm, LangOptions const& language)
    {
      std::int32_t depth = 0;

      while (auto const optToken = Lexer::findNextToken(loc, sm, language))
      {
        loc = optToken->getLocation();

        if (optToken->isOneOf(tok::l_paren, tok::r_paren))
        {
          depth += optToken->is(tok::l_paren) ? 1 : -1;
        }
        else if (depth == 0)
        {
          if (optToken->isOneOf(tok::l_brace, tok::arrow))
          {
            return false;
          }

          if (!optToken->is(tok::raw_identifier) ||
              !llvm::is_contained(
                {"mutable", "constexpr", "consteval", "static", "noexcept"}, optToken->getRawIdentifier()))
          {
            return true;
          }
        }
      }

      return true;
    }
  } // namespace

  void LambdaParamsCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(lambdaExpr(hasEmptyParameterList(), unless(isInTemplateInstantiation())).bind("lambda"), this);
  }

  void LambdaParamsCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* lambda = result.Nodes.getNodeAs<LambdaExpr>("lambda");

    if (auto const loc = lambda->getBeginLoc(); loc.isMacroID() || result.SourceManager->isInSystemHeader(loc))
    {
      return;
    }

    auto const* info = lambda->getCallOperator()->getTypeSourceInfo();

    if (info == nullptr)
    {
      return;
    }

    // A type attribute can hide the function type.
    auto const function = info->getTypeLoc().getAs<FunctionTypeLoc>();

    if (function.isNull())
    {
      return;
    }

    if (auto const parens = function.getParensRange();
        parens.isValid() && parens.getBegin().isFileID() && parens.getEnd().isFileID() &&
        !isFollowedByAttribute(parens.getEnd(), *result.SourceManager, result.Context->getLangOpts()))
    {
      diag(parens.getBegin(), "omit empty parameter list '()' in lambda");
    }
  }
} // namespace clang::tidy::aobus
