// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "CApiGlobalQualificationCheck.h"

#include "CalleeQualificationHelpers.h"

#include <clang/AST/Expr.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  void CApiGlobalQualificationCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(
      callExpr(callee(functionDecl(isExternC())), unless(isExpansionInSystemHeader())).bind("call"), this);
  }

  void CApiGlobalQualificationCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* call = result.Nodes.getNodeAs<CallExpr>("call");
    auto const* ref = externalCReference(*call, *result.SourceManager);

    if (ref == nullptr || ref->hasQualifier() || ref->getDecl()->isInStdNamespace() ||
        isCStandardLibraryFunction(ref->getDecl()->getName()))
    {
      return;
    }

    diag(ref->getLocation(), "external C library function '%0' must use global qualification '::%0'")
      << ref->getDecl()->getName();
  }
} // namespace clang::tidy::aobus
