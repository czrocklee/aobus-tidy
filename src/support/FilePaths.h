// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#pragma once

#include <clang/Basic/FileEntry.h>
#include <llvm/ADT/SmallString.h>
#include <llvm/ADT/StringRef.h>

#include <cstddef>

namespace clang
{
  class FileManager;
} // namespace clang

namespace clang::tidy::aobus
{
  constexpr std::size_t kInlinePathCapacity = 256;
  using PathBuffer = llvm::SmallString<kInlinePathCapacity>;

  // Whether a component of the path is "..". After a symbolic link, it does not lead back to the previous component.
  bool containsParentDirectory(llvm::StringRef path);

  // The absolute path with "/" and without dots. If link/.. leads elsewhere, this is the real path.
  // Empty if the file has none, as in some virtual file systems.
  PathBuffer absolutePath(FileEntryRef file, FileManager& files);
} // namespace clang::tidy::aobus
