// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "CalleeQualification.h"
#include "analysis/LookupIndex.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LangOptions.h>

#include <vector>

namespace clang::tidy::aobus
{
  /// Suggests :: for unqualified calls to external C functions. The separate
  /// standard-library check handles recognized C library names.
  class CApiGlobalQualificationCheck : public ClangTidyCheck
  {
  public:
    using ClangTidyCheck::ClangTidyCheck;

    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    LookupIndex _lookupIndex;
    std::vector<ExternalCall> _candidates;
  };
} // namespace clang::tidy::aobus
