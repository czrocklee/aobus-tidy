// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#include "FilePaths.h"

#include <clang/Basic/FileEntry.h>
#include <clang/Basic/FileManager.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/ADT/iterator_range.h>
#include <llvm/Support/Path.h>
#include <llvm/Support/VirtualFileSystem.h>

#include <tuple>

namespace clang::tidy::aobus
{
  bool containsParentDirectory(llvm::StringRef path)
  {
    return llvm::is_contained(llvm::make_range(llvm::sys::path::begin(path), llvm::sys::path::end(path)), "..");
  }

  PathBuffer absolutePath(FileEntryRef file, FileManager& files)
  {
    auto original = PathBuffer{file.getName()};
    std::ignore = files.makeAbsolutePath(original);
    auto path = PathBuffer{llvm::sys::path::convert_to_slash(original)};
    std::ignore = llvm::sys::path::remove_dots(path, true, llvm::sys::path::Style::posix);

    if (!containsParentDirectory(original))
    {
      return path;
    }

    if (auto const optSame = files.getOptionalFileRef(path); optSame && *optSame == file)
    {
      return path;
    }

    auto real = PathBuffer{};
    return files.getVirtualFileSystem().getRealPath(original, real)
             ? PathBuffer{}
             : PathBuffer{llvm::sys::path::convert_to_slash(real)};
  }
} // namespace clang::tidy::aobus
