// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "CApiGlobalQualificationCheck.h"

#include "CalleeQualification.h"
#include "QualifiedCall.h"
#include "analysis/Equivalence.h"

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
    auto const optCall = externalCall(*result.Nodes.getNodeAs<CallExpr>("call"), _lookupIndex);

    if (!optCall || optCall->qualifier || !optCall->function->isExternC() || optCall->function->isInStdNamespace() ||
        isCStandardLibraryFunction(optCall->function->getName()))
    {
      return;
    }

    _candidates.push_back(*optCall);
  }

  void CApiGlobalQualificationCheck::onEndOfTranslationUnit()
  {
    for (auto const& candidate : _candidates)
    {
      // The type-dependent calls among the candidates cannot select another function.
      if (isTypeDependentCall(*candidate.call) ||
          compareWithGlobalCall(*candidate.call, candidate.function->getASTContext()) == Equivalence::Same)
      {
        diag(candidate.nameLocation, "external C library function '%0' must use global qualification '::%0'")
          << candidate.function->getName();
      }
    }

    _candidates.clear();
  }
} // namespace clang::tidy::aobus
