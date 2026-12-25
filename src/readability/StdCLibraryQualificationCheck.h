// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "CalleeQualificationHelpers.h"
#include "support/LookupIndex.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

#include <vector>

namespace clang
{
  class CallExpr;
} // namespace clang

namespace clang::tidy::aobus
{
  class StdCLibraryQualificationCheck : public ClangTidyCheck
  {
  public:
    StdCLibraryQualificationCheck(StringRef name, ClangTidyContext* context);
    void storeOptions(ClangTidyOptions::OptionMap& options) override;

    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    struct Candidate final
    {
      CallExpr const* call = nullptr;
      ExternalCall callee;
    };

    std::vector<StringRef> const _checkedFunctions;
    ASTContext* _context = nullptr;
    LookupIndex _lookupIndex;
    std::vector<Candidate> _candidates;
  };
} // namespace clang::tidy::aobus
