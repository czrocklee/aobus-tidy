// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseRangesContainsCheck.h"

#include "AlgorithmHelpers.h"
#include "support/Instantiations.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Expr.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>

#include <vector>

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
    auto const search = hasOperands(algorithm::asWritten(find), algorithm::asWritten(algorithm::rangeEnd()));

    auto const count = ignoringParenImpCasts(
      cxxOperatorCallExpr(rangeCall,
                          hasArgument(0, declRefExpr(to(varDecl(hasName("::std::ranges::count"))))),
                          hasArgument(1, expr().bind("range")),
                          // contains() stops at the first match, and then reads the value less often, too.
                          hasArgument(2, unless(hasType(isVolatileQualified())))));
    auto const zero = ignoringParenImpCasts(integerLiteral(equals(0)));
    auto const operands = anyOf(search, hasOperands(count, zero));

    algorithm::matchSearchComparisons(*finder, this, operands);
    finder->addMatcher(binaryOperator(hasOperatorName(">"), hasLHS(count), hasRHS(zero)).bind("greater"), this);
  }

  namespace
  {
    StringRef messageFor(BoundNodes const& nodes, bool isSearch)
    {
      if (nodes.getNodeAs<Expr>("equal") != nullptr)
      {
        return isSearch ? "use !std::ranges::contains instead of std::ranges::find == end"
                        : "use !std::ranges::contains instead of std::ranges::count == 0";
      }

      if (nodes.getNodeAs<Expr>("greater") != nullptr)
      {
        return "use std::ranges::contains instead of std::ranges::count > 0";
      }

      return isSearch ? "use std::ranges::contains instead of std::ranges::find != end"
                      : "use std::ranges::contains instead of std::ranges::count != 0";
    }
  } // namespace

  void UseRangesContainsCheck::check(MatchFinder::MatchResult const& result)
  {
    _context = result.Context;
    _candidates.push_back(result.Nodes);
  }

  void UseRangesContainsCheck::onEndOfTranslationUnit()
  {
    auto findings = std::vector<Finding>{};

    for (auto const& nodes : _candidates)
    {
      auto const& comparison = *algorithm::findComparison(nodes);
      auto const& range = *nodes.getNodeAs<Expr>("range");
      bool const isSearch = nodes.getNodeAs<CallExpr>("find") != nullptr;
      // count exhausts an input stream even when the first element matches.
      bool const canReplace = isSearch
                                ? algorithm::isEndOfSearchRange(nodes, *_context)
                                : algorithm::isMultipassRange(range, *_context) && algorithm::isStableRange(range);

      if (canReplace && algorithm::isEditable(comparison, _context->getSourceManager()))
      {
        findings.push_back({.expression = &comparison, .message = messageFor(nodes, isSearch)});
      }
    }

    reportUnanimous(findings,
                    *_context,
                    [this](Finding const& finding) { diag(finding.expression->getBeginLoc(), finding.message); });
    _candidates.clear();
  }
} // namespace clang::tidy::aobus
