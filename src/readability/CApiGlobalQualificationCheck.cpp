// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "CApiGlobalQualificationCheck.h"

#include "CalleeQualificationHelpers.h"

#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  void CApiGlobalQualificationCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(
      traverse(TK_IgnoreUnlessSpelledInSource, callExpr(unless(isExpansionInSystemHeader())).bind("call")), this);
  }

  void CApiGlobalQualificationCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* call = result.Nodes.getNodeAs<CallExpr>("call");
    auto const optCall = externalCall(*call, *result.Context);

    if (!optCall || optCall->qualifier || !optCall->function->isExternC() || optCall->function->isInStdNamespace() ||
        isCStandardLibraryFunction(optCall->function->getName()))
    {
      return;
    }

    diag(optCall->nameLocation, "external C library function '%0' must use global qualification '::%0'")
      << optCall->function->getName();
  }
} // namespace clang::tidy::aobus
