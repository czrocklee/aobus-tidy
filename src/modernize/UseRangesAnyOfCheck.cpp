// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseRangesAnyOfCheck.h"

#include "AlgorithmHelpers.h"

#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  void UseRangesAnyOfCheck::registerMatchers(MatchFinder* finder)
  {
    // The range overload has three parameters including the optional projection.
    // Argument zero in the call is the function object, not a parameter.
    auto const findObject =
      varDecl(hasAnyName("::std::ranges::find_if", "::std::ranges::find_if_not")).bind("algorithm");
    auto const search = cxxOperatorCallExpr(hasOverloadedOperatorName("()"),
                                            callee(cxxMethodDecl(parameterCountIs(3))),
                                            hasArgument(0, declRefExpr(to(findObject))),
                                            hasArgument(1, expr().bind("range")));
    auto const end = algorithm::rangeEnd();
    auto const operands =
      hasOperands(ignoringImplicit(ignoringParenImpCasts(search)), ignoringImplicit(ignoringParenImpCasts(end)));

    algorithm::matchSearchComparisons(*finder, this, operands);
  }

  void UseRangesAnyOfCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* equal = result.Nodes.getNodeAs<Expr>("equal");
    auto const* comparison = equal != nullptr ? equal : result.Nodes.getNodeAs<Expr>("unequal");
    auto const source = comparison->getSourceRange();

    if (!algorithm::isFileSpelled(*comparison) || !algorithm::isEndOfSearchRange(result.Nodes))
    {
      return;
    }

    if (result.Nodes.getNodeAs<VarDecl>("algorithm")->getName() == "find_if")
    {
      diag(source.getBegin(),
           equal != nullptr ? "use std::ranges::none_of instead of std::ranges::find_if == end()"
                            : "use std::ranges::any_of instead of std::ranges::find_if != end()");
    }
    else
    {
      diag(source.getBegin(),
           equal != nullptr ? "use std::ranges::all_of instead of std::ranges::find_if_not == end()"
                            : "use !std::ranges::all_of instead of std::ranges::find_if_not != end()");
    }
  }
} // namespace clang::tidy::aobus
