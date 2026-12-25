// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "StdCLibraryQualificationCheck.h"

#include "CalleeQualificationHelpers.h"
#include "semantics/Equivalence.h"
#include "semantics/QualifiedCall.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/AST/NestedNameSpecifier.h> // NOLINT(misc-include-cleaner) -- inline location accessors
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>

#include <algorithm>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  StdCLibraryQualificationCheck::StdCLibraryQualificationCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _checkedFunctions{utils::options::parseStringList(Options.get("CheckedFunctions", ""))}
  {
    for (StringRef function : _checkedFunctions)
    {
      if (!isCStandardLibraryFunction(function))
      {
        configurationDiag("unrecognized C standard library function '%0'") << function;
      }
    }
  }

  void StdCLibraryQualificationCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "CheckedFunctions", utils::options::serializeStringList(_checkedFunctions));
  }

  void StdCLibraryQualificationCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(
      traverse(TK_IgnoreUnlessSpelledInSource, callExpr(unless(isExpansionInSystemHeader())).bind("call")), this);
  }

  void StdCLibraryQualificationCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* call = result.Nodes.getNodeAs<CallExpr>("call");
    auto const optCall = externalCall(*call, *result.Context, _lookupIndex);

    if (!optCall || optCall->isFoundThroughStd)
    {
      return;
    }

    auto const name = optCall->function->getName();

    if (!isCStandardLibraryFunction(name) || !isInStandardNamespace(name, getLangOpts()) ||
        (!_checkedFunctions.empty() && !std::ranges::contains(_checkedFunctions, name)))
    {
      return;
    }

    _context = result.Context;
    _candidates.push_back({.call = call, .callee = *optCall});
  }

  void StdCLibraryQualificationCheck::onEndOfTranslationUnit()
  {
    for (auto const& [call, callee] : _candidates)
    {
      if (auto const comparison = compareWithStdCall(*call, *_context);
          comparison == Equivalence::Same ||
          (comparison == Equivalence::Unknown && !canStdOverloadDiffer(*call, *callee.function, *_context)))
      {
        diag(callee.qualifier ? callee.qualifier.getBeginLoc() : callee.nameLocation,
             "C standard library function '%0' should use 'std::%0' via <c...> header")
          << callee.function->getName();
      }
    }

    _candidates.clear();
  }
} // namespace clang::tidy::aobus
