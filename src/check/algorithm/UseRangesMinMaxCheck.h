// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LangOptions.h>

#include <vector>

namespace clang::tidy::aobus
{
  class UseRangesMinMaxCheck : public ClangTidyCheck
  {
  public:
    using ClangTidyCheck::ClangTidyCheck;

    bool isLanguageVersionSupported(LangOptions const& langOpts) const override { return langOpts.CPlusPlus20; }

    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    std::vector<ast_matchers::BoundNodes> _candidates;
  };
} // namespace clang::tidy::aobus
