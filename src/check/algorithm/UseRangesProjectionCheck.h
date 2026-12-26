// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "RangeAlgorithms.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LangOptions.h>

#include <vector>

namespace clang
{
  class CallExpr;
  class LambdaExpr;
  class ValueDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  class UseRangesProjectionCheck : public ClangTidyCheck
  {
  public:
    using ClangTidyCheck::ClangTidyCheck;

    bool isLanguageVersionSupported(LangOptions const& langOpts) const override { return langOpts.CPlusPlus20; }

    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    struct Candidate final
    {
      CallExpr const* call = nullptr;
      LambdaExpr const* lambda = nullptr;
      ValueDecl const* member = nullptr;
      ProjectionForm form = ProjectionForm::Predicate;
    };

    std::vector<Candidate> _candidates;
  };
} // namespace clang::tidy::aobus
