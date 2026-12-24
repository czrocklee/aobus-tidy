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
  /// Enforces the unused-value suppression style:
  /// - No void casts to suppress unused warnings (use [[maybe_unused]] or
  ///   anonymous parameters instead).
  /// - Void casts that discard a computed value must use 'std::ignore = expr'.
  /// - 'std::ignore = var' on a plain variable read is the inverse misuse;
  ///   the declaration should carry [[maybe_unused]] instead.
  class UnusedSuppressionStyleCheck : public ClangTidyCheck
  {
  public:
    UnusedSuppressionStyleCheck(StringRef name, ClangTidyContext* context)
      : ClangTidyCheck{name, context}
    {
    }

    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus17; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
  };
} // namespace clang::tidy::aobus
