// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

#include <optional>
#include <vector>

namespace clang::tidy::aobus
{
  /// Enforces the threading policy:
  /// - Prefer std::jthread over std::thread.
  /// - Prefer std::scoped_lock over std::unique_lock where possible.
  /// - Flag volatile variables without trying to infer which ones are shared.
  /// These are suggestions, not automatic fixes.
  class ThreadingPolicyCheck : public ClangTidyCheck
  {
  public:
    ThreadingPolicyCheck(StringRef name, ClangTidyContext* context);

    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus11; }
    void storeOptions(ClangTidyOptions::OptionMap& options) override;

    std::optional<TraversalKind> getCheckTraversalKind() const override { return TK_IgnoreUnlessSpelledInSource; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;

  private:
    std::vector<StringRef> const _rules;
  };
} // namespace clang::tidy::aobus
