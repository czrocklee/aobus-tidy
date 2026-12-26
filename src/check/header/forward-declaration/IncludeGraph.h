// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/SmallVector.h>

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

    /// Whether a directive in one file names the other.
    bool hasInclude(FileEntry const* includer, FileEntry const* file) const;

    /// Drops files from the list until the translation unit can lose the text of all of them, which includes other
    /// files. Then every need of the remaining files still has a provider.
    void removeNeeded(FileEntry const* mainFile, llvm::SmallVectorImpl<FileEntry const*>& files) const;

  private:
    class Observer;

    struct Need final
    {
      FileEntry const* user;
      std::vector<FileEntry const*> providers;
    };

    using FileSet = llvm::SmallPtrSet<FileEntry const*, 32>;

    /// The files that this one includes, directly or not, and the file itself. Does not enter the omitted files.
    FileSet findIncluded(FileEntry const* file, llvm::ArrayRef<FileEntry const*> omitted) const;

    llvm::DenseMap<FileEntry const*, llvm::SmallPtrSet<FileEntry const*, 8>> _includes;
    std::vector<Need> _needs;
    // What the files that test a macro need. Undefining the macro forgets them.
    llvm::DenseMap<IdentifierInfo const*, std::vector<Need>> _conditions;
  };
} // namespace clang::tidy::aobus
