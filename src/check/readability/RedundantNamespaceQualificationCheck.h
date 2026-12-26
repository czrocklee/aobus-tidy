// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>

#include <memory>

namespace clang::tidy::aobus
{
  class BlockScopeNames;

  class RedundantNamespaceQualificationCheck : public ClangTidyCheck
  {
  public:
    RedundantNamespaceQualificationCheck(StringRef name, ClangTidyContext* context);
    ~RedundantNamespaceQualificationCheck() override;
    RedundantNamespaceQualificationCheck(RedundantNamespaceQualificationCheck const&) = delete;
    RedundantNamespaceQualificationCheck& operator=(RedundantNamespaceQualificationCheck const&) = delete;
    RedundantNamespaceQualificationCheck(RedundantNamespaceQualificationCheck&&) = delete;
    RedundantNamespaceQualificationCheck& operator=(RedundantNamespaceQualificationCheck&&) = delete;

    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    std::unique_ptr<BlockScopeNames> _blockScopeNamesPtr;
  };
} // namespace clang::tidy::aobus
