// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseRangesAnyOfCheck.h"

#include "AlgorithmHelpers.h"
#include "support/Instantiations.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>

#include <vector>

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
    auto const operands = hasOperands(algorithm::asWritten(search), algorithm::asWritten(end));

    algorithm::matchSearchComparisons(*finder, this, operands);
  }

  namespace
  {
    StringRef messageFor(BoundNodes const& nodes)
    {
      bool const isEqual = nodes.getNodeAs<Expr>("equal") != nullptr;

      if (nodes.getNodeAs<VarDecl>("algorithm")->getName() == "find_if")
      {
        return isEqual ? "use std::ranges::none_of instead of std::ranges::find_if == end()"
                       : "use std::ranges::any_of instead of std::ranges::find_if != end()";
      }

      return isEqual ? "use std::ranges::all_of instead of std::ranges::find_if_not == end()"
                     : "use !std::ranges::all_of instead of std::ranges::find_if_not != end()";
    }
  } // namespace

  void UseRangesAnyOfCheck::check(MatchFinder::MatchResult const& result)
  {
    _context = result.Context;
    _candidates.push_back(result.Nodes);
  }

  void UseRangesAnyOfCheck::onEndOfTranslationUnit()
  {
    auto findings = std::vector<Finding>{};

    for (auto const& nodes : _candidates)
    {
      auto const& comparison = *algorithm::findComparison(nodes);

      if (algorithm::isEndOfSearchRange(nodes, *_context) &&
          algorithm::isEditable(comparison, _context->getSourceManager()))
      {
        findings.push_back({.expression = &comparison, .message = messageFor(nodes)});
      }
    }

    reportUnanimous(findings,
                    *_context,
                    [this](Finding const& finding) { diag(finding.expression->getBeginLoc(), finding.message); });
    _candidates.clear();
  }
} // namespace clang::tidy::aobus
