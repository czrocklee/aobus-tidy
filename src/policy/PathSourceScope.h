// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/Support/Regex.h>

#include <string>
#include <vector>

namespace clang
{
  class SourceManager;
}

namespace clang::tidy::aobus
{
  class PathSourceScope final
  {
  public:
    PathSourceScope(ClangTidyCheck const& check, ClangTidyCheck::OptionsView const& options);

    void storeOptions(ClangTidyCheck::OptionsView const& view, ClangTidyOptions::OptionMap& options) const;
    bool shouldCheck(SourceManager const& sourceManager, SourceLocation location) const;

  private:
    struct Root final
    {
      std::string path;
      bool windows;
    };

    std::string _sourceRootsJson;
    std::string _excludedPattern;
    std::string _includedPattern;
    llvm::Regex _excluded;
    llvm::Regex _included;
    std::vector<Root> _roots;

    // File IDs are local to this check's translation unit.
    mutable FileID _cachedFileId;
    mutable bool _cachedShouldCheck = true;
  };
} // namespace clang::tidy::aobus
