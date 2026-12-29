// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "StdCLibraryQualificationCheck.h"

#include "CalleeQualification.h"
#include "QualifiedCall.h"
#include "analysis/Equivalence.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/AST/NestedNameSpecifier.h> // NOLINT(misc-include-cleaner) -- inline location accessors
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/TargetInfo.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/TargetParser/Triple.h>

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
    auto const optCall = externalCall(*result.Nodes.getNodeAs<CallExpr>("call"), _lookupIndex);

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

    _candidates.push_back(*optCall);
  }

  void StdCLibraryQualificationCheck::onEndOfTranslationUnit()
  {
    for (auto const& candidate : _candidates)
    {
      auto const& context = candidate.function->getASTContext();
      auto const name = candidate.function->getName();
      auto const comparison = compareWithStdCall(*candidate.call, context);

      // MSVC's <cstdlib> and <cuchar> don't import these names into std.
      bool const requiresProof = llvm::is_contained({"aligned_alloc", "c8rtomb", "mbrtoc8"}, name) &&
                                 context.getTargetInfo().getTriple().isWindowsMSVCEnvironment();

      if (comparison == Equivalence::Same ||
          (comparison == Equivalence::Unknown && !requiresProof && !canStdOverloadDiffer(candidate)))
      {
        diag(candidate.qualifier ? candidate.qualifier.getBeginLoc() : candidate.nameLocation,
             "C standard library function '%0' should use 'std::%0' via <c...> header")
          << name;
      }
    }

    _candidates.clear();
  }
} // namespace clang::tidy::aobus
