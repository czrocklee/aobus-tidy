// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "Instantiations.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/DenseMap.h>

#include <vector>

namespace clang
{
  class ASTContext;
} // namespace clang

namespace clang::tidy::aobus
{
  class UseStartsWithCheck : public ClangTidyCheck
  {
  public:
    using ClangTidyCheck::ClangTidyCheck;

    bool isLanguageVersionSupported(LangOptions const& langOpts) const override { return langOpts.CPlusPlus20; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    ASTContext* _context = nullptr;
    std::vector<Finding> _findings;
    llvm::DenseMap<SourceLocation, bool> _explicitArgsProven;
  };
} // namespace clang::tidy::aobus
