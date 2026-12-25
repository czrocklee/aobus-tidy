// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

#include <vector>

namespace clang
{
  class ASTContext;
} // namespace clang

namespace clang::tidy::aobus
{
  class UseRangesContainsCheck : public ClangTidyCheck
  {
  public:
    UseRangesContainsCheck(StringRef name, ClangTidyContext* context)
      : ClangTidyCheck{name, context}
    {
    }

    bool isLanguageVersionSupported(LangOptions const& langOpts) const override { return langOpts.CPlusPlus23; }

    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    ASTContext* _context = nullptr;
    // The comparisons that could be replaced.
    std::vector<ast_matchers::BoundNodes> _candidates;
  };
} // namespace clang::tidy::aobus
