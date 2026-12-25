// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

#include <vector>

namespace clang
{
  class ASTContext;
  class CallExpr;
  class LambdaExpr;
  class ValueDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  class UseRangesProjectionCheck : public ClangTidyCheck
  {
  public:
    UseRangesProjectionCheck(StringRef name, ClangTidyContext* context)
      : ClangTidyCheck{name, context}
    {
    }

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
      bool isOrdering = false;
    };

    ASTContext const* _context = nullptr;
    std::vector<Candidate> _candidates;
  };
} // namespace clang::tidy::aobus
