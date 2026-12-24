// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseRangesMinMaxCheck.h"

#include "AlgorithmHelpers.h"

#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  void UseRangesMinMaxCheck::registerMatchers(MatchFinder* finder)
  {
    auto const element =
      callExpr(callee(functionDecl(hasAnyName("::std::min_element", "::std::max_element")).bind("algorithm")),
               anyOf(argumentCountIs(2), argumentCountIs(3)),
               algorithm::wholeContainer());
    auto const operand = hasUnaryOperand(ignoringParenImpCasts(element));
    // ranges::min/max copy the value. Don't change the identity of a reference,
    // require copying a noncopyable element, or assume a proxy is the value type.
    auto const number = qualType(anyOf(isInteger(), realFloatingPointType()));
    auto const byValue =
      anyOf(hasParent(varDecl(hasType(number))), hasParent(returnStmt(forCallable(functionDecl(returns(number))))));
    auto const value = allOf(operand, hasType(number), byValue);
    finder->addMatcher(
      traverse(TK_IgnoreUnlessSpelledInSource, unaryOperator(hasOperatorName("*"), value).bind("dereference")), this);
    finder->addMatcher(
      traverse(TK_IgnoreUnlessSpelledInSource,
               cxxOperatorCallExpr(hasOverloadedOperatorName("*"), argumentCountIs(1), value).bind("dereference")),
      this);
  }

  void UseRangesMinMaxCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* root = result.Nodes.getNodeAs<Expr>("dereference");

    if (!algorithm::isFileSpelled(*root))
    {
      return;
    }

    bool const isMin = result.Nodes.getNodeAs<FunctionDecl>("algorithm")->getName() == "min_element";
    diag(root->getBeginLoc(), "use std::ranges::%select{min|max}0 instead of dereferencing %select{min|max}0_element")
      << (isMin ? 0 : 1);
  }
} // namespace clang::tidy::aobus
