// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/DenseSet.h>

#include <vector>

namespace clang
{
  class Preprocessor;
} // namespace clang

namespace clang::tidy::aobus
{
  class StrictForwardDeclarationCheck : public ClangTidyCheck
  {
  public:
    StrictForwardDeclarationCheck(StringRef name, ClangTidyContext* context);
    void storeOptions(ClangTidyOptions::OptionMap& options) override;

    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus; }
    void registerPPCallbacks(SourceManager const& sources,
                             Preprocessor* preprocessor,
                             Preprocessor* moduleExpander) override;
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    std::vector<StringRef> _customSmartPointerNames;
    // Files that define macros used in the main file.
    llvm::DenseSet<FileID> _macroFiles;
  };
} // namespace clang::tidy::aobus
