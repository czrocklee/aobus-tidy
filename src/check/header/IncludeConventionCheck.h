// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "IncludeSpellingMap.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/FileEntry.h>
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

    struct Directive final
    {
      SourceLocation hashLoc;
      // Whether #include_next continues a search that another spelling would restart.
      bool isNext;
      bool isAngled;
      StringRef fileName;
      CharSourceRange filenameRange;
      OptionalFileEntryRef file;
      SrcMgr::CharacteristicKind fileType;
    };

    void checkInclude(Directive const& directive, Preprocessor& pp);
    void noteIncludeNext(SourceLocation loc, SourceManager const& sm);

  private:
    struct DelimiterWarning final
    {
      SourceLocation hashLoc;
      SourceLocation loc;
      std::string fileName;
      bool isAngled;
      bool isSystem;
    };

    void warnDelimiter(SourceLocation loc, StringRef fileName, bool isAngled, bool isSystem);

    std::vector<StringRef> _projectIncludePrefixes;
    std::vector<StringRef> _ignoredIncludes;
    std::vector<StringRef> _ignoredIncludeSuffixes;
    std::string _mapFilename;
    IncludeSpellingMap _spellings;
    std::vector<DelimiterWarning> _pendingDelimiters;
    std::vector<SourceLocation> _mainFileIncludeLocs;
    SourceLocation _firstMainFileDeclarationLoc;
    SourceLocation _lastMainFileIncludeLoc;
  };
} // namespace clang::tidy::aobus
