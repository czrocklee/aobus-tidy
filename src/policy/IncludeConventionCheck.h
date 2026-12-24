// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "IncludeSpellingMap.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>

#include <string>
#include <vector>

namespace clang
{
  class Preprocessor;
} // namespace clang

namespace clang::tidy::aobus
{
  class IncludeConventionCheck : public ClangTidyCheck
  {
  public:
    IncludeConventionCheck(StringRef name, ClangTidyContext* context);
    void storeOptions(ClangTidyOptions::OptionMap& options) override;

    void registerPPCallbacks(SourceManager const& sm, Preprocessor* pp, Preprocessor* moduleExpanderPP) override;
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

    void checkInclude(SourceLocation hashLoc,
                      bool isAngled,
                      StringRef fileName,
                      StringRef resolvedPath,
                      CharSourceRange filenameRange,
                      SrcMgr::CharacteristicKind fileType,
                      SourceManager const& sm);

  private:
    std::vector<StringRef> _projectIncludePrefixes;
    std::vector<StringRef> _ignoredIncludes;
    std::vector<StringRef> _ignoredIncludeSuffixes;
    std::string _mapFilename;
    IncludeSpellingMap _spellings;
    std::vector<SourceLocation> _mainFileIncludeLocs;
    SourceLocation _firstMainFileDeclarationLoc;
    SourceLocation _lastMainFileIncludeLoc;
  };
} // namespace clang::tidy::aobus
