// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/SmallPtrSet.h>

#include <vector>

namespace clang
{
  class FileEntry;
  class IdentifierInfo;
  class Preprocessor;
  class SourceManager;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Which files of a translation unit include which, and what they need from each other.
  class IncludeGraph final
  {
  public:
    /// Records the includes that the preprocessor sees from now on, and the macros that files need from each other.
    void observe(SourceManager const& sources, Preprocessor& preprocessor);
    void clear();

    /// Records that a file uses something that any one of the providers supplies.
    void addNeed(FileEntry const* user, llvm::ArrayRef<FileEntry const*> providers);

    /// From # through the closing delimiter of a unique, literal #include in the main file.
    CharSourceRange directInclude(FileEntry const* provider) const;

    /// Whether omitting the provider everywhere would leave a remaining file without something it needs.
    bool isNeeded(FileEntry const* mainFile, FileEntry const* provider) const;

  private:
    class Observer;

    struct Need final
    {
      FileEntry const* user;
      std::vector<FileEntry const*> providers;
    };

    llvm::DenseMap<FileEntry const*, llvm::SmallPtrSet<FileEntry const*, 8>> _includes;
    llvm::DenseMap<FileEntry const*, CharSourceRange> _directIncludes;
    std::vector<Need> _needs;
    // What the files that test a macro need. Undefining the macro forgets them.
    llvm::DenseMap<IdentifierInfo const*, std::vector<Need>> _conditions;
  };
} // namespace clang::tidy::aobus
