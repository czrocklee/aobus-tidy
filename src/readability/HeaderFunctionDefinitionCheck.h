// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

namespace clang::tidy::aobus
{
  /// Checks a header only when it is the main file. Ordinary definitions may
  /// contain at most one simple statement, regardless of physical line count.
  class HeaderFunctionDefinitionCheck final : public ClangTidyCheck
  {
  public:
    HeaderFunctionDefinitionCheck(StringRef name, ClangTidyContext* context)
      : ClangTidyCheck{name, context}
    {
    }

    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
  };
} // namespace clang::tidy::aobus
