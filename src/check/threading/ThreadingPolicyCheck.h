// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "analysis/ConditionalCode.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/DenseMap.h>

#include <optional>
#include <vector>

namespace clang::tidy::aobus
{
  /// Enforces the threading policy:
  /// - Prefer std::jthread over std::thread.
  /// - Prefer std::scoped_lock over std::unique_lock where possible.
  /// - Flag volatile variables and fields without trying to infer which ones are shared.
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
    void onEndOfTranslationUnit() override;

    void registerPPCallbacks(SourceManager const& sm, Preprocessor* pp, Preprocessor* moduleExpanderPP) override;

  private:
    bool isScopedLockEnabled() const;
    bool isMentionedLater(VarDecl const& variable);

    std::vector<StringRef> const _rules;
    std::vector<StringRef> const _ignoredVolatileRecords;
    ConditionalCode _conditionalCode;
    std::vector<DeclaratorDecl const*> _threads;
    llvm::DenseMap<SourceLocation, bool> _fixedAddresses;
  };
} // namespace clang::tidy::aobus
