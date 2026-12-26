// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "analysis/ConditionalCode.h"
#include "analysis/RaiiHeuristics.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

#include <cstdint>

namespace clang::tidy::aobus
{
  class UseIfInitStatementCheck : public ClangTidyCheck
  {
  public:
    UseIfInitStatementCheck(StringRef name, ClangTidyContext* context);
    bool isLanguageVersionSupported(LangOptions const& langOpts) const override { return langOpts.CPlusPlus17; }
    void storeOptions(ClangTidyOptions::OptionMap& options) override;
    void registerPPCallbacks(SourceManager const& sm, Preprocessor* pp, Preprocessor* moduleExpanderPP) override;
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;

  private:
    void handleImplicitIf(ast_matchers::MatchFinder::MatchResult const& result);
    void handleExplicitBlock(ast_matchers::MatchFinder::MatchResult const& result);

    RaiiHeuristics _raii;
    ConditionalCode _conditionalCode;
    std::uint32_t const _maxDeclarationLength;
  };
} // namespace clang::tidy::aobus
