// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "LambdaParamsCheck.h"

#include <clang/AST/DeclCXX.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/STLExtras.h>

#include <cstdint>
#include <optional>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4100)
#endif
    AST_MATCHER(LambdaExpr, hasEmptyParameterList)
    {
      auto const* call = Node.getCallOperator();
      return Node.hasExplicitParameters() && call->getNumParams() == 0 && !call->isVariadic() &&
             !call->getTrailingRequiresClause();
    }
#ifdef _MSC_VER
#pragma warning(pop)
#endif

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

    // The text between the parentheses: nothing or void. Anything else depends on the configuration.
    std::optional<StringRef> writtenParameters(SourceRange parens, SourceManager const& sm, LangOptions const& language)
    {
      auto text = StringRef{"()"};

      for (auto loc = parens.getBegin(); auto const optToken = Lexer::findNextToken(loc, sm, language);)
      {
        loc = optToken->getLocation();

        if (loc == parens.getEnd())
        {
          // A directive hides its tokens from the lexer.
          auto const between = Lexer::getSourceText(CharSourceRange::getTokenRange(parens), sm, language);
          return between.contains('#') ? std::nullopt : std::optional{text};
        }

        if (!optToken->is(tok::raw_identifier) || optToken->getRawIdentifier() != "void")
        {
          return std::nullopt;
        }

        text = "(void)";
      }

      return std::nullopt;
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
      if (auto const optParameters = writtenParameters(parens, *result.SourceManager, result.Context->getLangOpts());
          optParameters)
      {
        diag(parens.getBegin(), "omit empty parameter list '%0' in lambda") << *optParameters;
      }
    }
  }
} // namespace clang::tidy::aobus
