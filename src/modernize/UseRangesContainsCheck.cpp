// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseRangesContainsCheck.h"

#include "AlgorithmHelpers.h"

#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  void UseRangesContainsCheck::registerMatchers(MatchFinder* finder)
  {
    // Argument zero is the function object; only the range overload has
    // a default projection in slot three.
    auto const rangeCall = allOf(hasOverloadedOperatorName("()"), hasArgument(3, cxxDefaultArgExpr()));
    auto const find = cxxOperatorCallExpr(rangeCall,
                                          hasArgument(0, declRefExpr(to(varDecl(hasName("::std::ranges::find"))))),
                                          hasArgument(1, expr().bind("range")))
                        .bind("find");
    auto const search = hasOperands(
      ignoringImplicit(ignoringParenImpCasts(find)), ignoringImplicit(ignoringParenImpCasts(algorithm::rangeEnd())));

    // count exhausts an input stream even when the first element matches.
    auto const count = ignoringParenImpCasts(
      cxxOperatorCallExpr(rangeCall,
                          hasArgument(0, declRefExpr(to(varDecl(hasName("::std::ranges::count"))))),
                          hasArgument(1, expr(algorithm::multipassRange()).bind("range"))));
    auto const zero = ignoringParenImpCasts(integerLiteral(equals(0)));
    auto const operands = anyOf(search, hasOperands(count, zero));

    algorithm::matchSearchComparisons(*finder, this, operands);
    finder->addMatcher(binaryOperator(hasOperatorName(">"), hasLHS(count), hasRHS(zero)).bind("greater"), this);
  }

  void UseRangesContainsCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* equal = result.Nodes.getNodeAs<Expr>("equal");
    auto const* unequal = result.Nodes.getNodeAs<Expr>("unequal");
    auto const* comparison = equal != nullptr ? equal : unequal;

    if (comparison == nullptr)
    {
      comparison = result.Nodes.getNodeAs<Expr>("greater");
    }

    if (!algorithm::isFileSpelled(*comparison))
    {
      return;
    }

    if (result.Nodes.getNodeAs<CallExpr>("find") != nullptr)
    {
      if (!algorithm::isEndOfSearchRange(result.Nodes))
      {
        return;
      }

      diag(comparison->getBeginLoc(),
           equal != nullptr ? "use !std::ranges::contains instead of std::ranges::find == end"
                            : "use std::ranges::contains instead of std::ranges::find != end");
    }
    else if (!algorithm::isStableRange(*result.Nodes.getNodeAs<Expr>("range")))
    {
      return;
    }
    else if (equal != nullptr)
    {
      diag(comparison->getBeginLoc(), "use !std::ranges::contains instead of std::ranges::count == 0");
    }
    else if (unequal != nullptr)
    {
      diag(comparison->getBeginLoc(), "use std::ranges::contains instead of std::ranges::count != 0");
    }
    else
    {
      diag(comparison->getBeginLoc(), "use std::ranges::contains instead of std::ranges::count > 0");
    }
  }
} // namespace clang::tidy::aobus
