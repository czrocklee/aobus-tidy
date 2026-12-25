// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/Decl.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/SmallPtrSet.h>

#include <vector>

namespace clang::tidy::aobus
{
  /// Distinguishes span names from instant names and flags redundant compounds
  /// such as elapsedDuration.
  class ChronoNamingConventionCheck : public ClangTidyCheck
  {
  public:
    ChronoNamingConventionCheck(StringRef name, ClangTidyContext* context);
    void storeOptions(ClangTidyOptions::OptionMap& options) override;
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;

  private:
    bool isEventName(StringRef name) const;
    bool isShortTimePointName(StringRef name) const;
    StringRef redundantStem(StringRef name) const;

    std::vector<StringRef> _durationNouns;
    std::vector<StringRef> _timePointNouns;
    std::vector<StringRef> _genericSuffixes;
    std::vector<StringRef> _strongStems;
    std::vector<StringRef> _conversionPrefixes;
    std::vector<StringRef> _shortTimePointNames;
    StringRef _eventSuffix;
    StringRef _samplePrefix;
    llvm::SmallPtrSet<FunctionDecl const*, 16> _checkedFunctions;
  };
} // namespace clang::tidy::aobus
