// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "CApiGlobalQualificationCheck.h"

#include "CalleeQualificationHelpers.h"
#include "semantics/Equivalence.h"
#include "semantics/QualifiedCall.h"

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
    auto const optCall = externalCall(*call, *result.Context, _lookupIndex);

    if (!optCall || optCall->qualifier || !optCall->function->isExternC() || optCall->function->isInStdNamespace() ||
        isCStandardLibraryFunction(optCall->function->getName()))
    {
      return;
    }

    _context = result.Context;
    _candidates.push_back({.call = call, .callee = *optCall});
  }

  void CApiGlobalQualificationCheck::onEndOfTranslationUnit()
  {
    for (auto const& [call, callee] : _candidates)
    {
      // The type-dependent calls among the candidates cannot select another function.
      if (isTypeDependentCall(*call) || compareWithGlobalCall(*call, *_context) == Equivalence::Same)
      {
        diag(callee.nameLocation, "external C library function '%0' must use global qualification '::%0'")
          << callee.function->getName();
      }
    }

    _candidates.clear();
  }
} // namespace clang::tidy::aobus
