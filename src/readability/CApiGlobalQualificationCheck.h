// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "CalleeQualificationHelpers.h"
#include "support/LookupIndex.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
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
  /// Suggests :: for unqualified calls to external C functions. The separate
  /// standard-library check handles recognized C library names.
  class CApiGlobalQualificationCheck : public ClangTidyCheck
  {
  public:
    CApiGlobalQualificationCheck(StringRef name, ClangTidyContext* context)
      : ClangTidyCheck{name, context}
    {
    }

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

    ASTContext* _context = nullptr;
    LookupIndex _lookupIndex;
    std::vector<Candidate> _candidates;
  };
} // namespace clang::tidy::aobus
