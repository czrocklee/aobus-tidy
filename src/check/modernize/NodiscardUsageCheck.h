// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "analysis/RaiiHeuristics.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

#include <vector>

namespace clang::tidy::aobus
{
  class NodiscardUsageCheck : public ClangTidyCheck
  {
  public:
    NodiscardUsageCheck(StringRef name, ClangTidyContext* context);
    bool isLanguageVersionSupported(LangOptions const& langOpts) const override { return langOpts.CPlusPlus17; }
    void storeOptions(ClangTidyOptions::OptionMap& options) override;
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;

  private:
    RaiiHeuristics _raii;
    std::vector<StringRef> _allowedNodiscardTypes;
  };
} // namespace clang::tidy::aobus
