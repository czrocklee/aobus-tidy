// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>

namespace clang::tidy::aobus
{
  /// Checks std::optional binding names and distinguishes boolean contexts
  /// from uses that materialize a bool.
  class OptionalNamingAndUsageCheck : public ClangTidyCheck
  {
  public:
    OptionalNamingAndUsageCheck(StringRef name, ClangTidyContext* context);
    void storeOptions(ClangTidyOptions::OptionMap& options) override;
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;

  private:
    StringRef _optionalPrefix;
    StringRef _ignoredPrefix;
  };
} // namespace clang::tidy::aobus
