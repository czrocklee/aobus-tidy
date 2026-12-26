// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#pragma once

#include <clang/Basic/FileEntry.h>
#include <llvm/ADT/StringMap.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>

#include <string>
#include <vector>

namespace clang
{
  class FileManager;
} // namespace clang

namespace clang::tidy::aobus
{
  class IncludeSpellingMap final
  {
  public:
    llvm::Error load(llvm::StringRef filename);
    llvm::StringRef lookup(FileEntryRef file, FileManager& files) const;

  private:
    struct Root final
    {
      std::string path;
      // Differs if a component of the path is a symbolic link.
      std::string realPath;
    };

    llvm::StringMap<std::string> _paths;
    std::vector<Root> _roots;
  };
} // namespace clang::tidy::aobus
