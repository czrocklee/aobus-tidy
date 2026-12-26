// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#include "FilePaths.h"

#include <clang/Basic/FileEntry.h>
#include <clang/Basic/FileManager.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/ADT/Twine.h>
#include <llvm/ADT/iterator_range.h>
#include <llvm/Support/Error.h>
#include <llvm/Support/Path.h>
#include <llvm/Support/Process.h>
#include <llvm/Support/VirtualFileSystem.h>

#include <string>
#include <tuple>

namespace clang::tidy::aobus
{
  llvm::Expected<std::string> expandPathVariables(llvm::StringRef path)
  {
    auto expanded = std::string{};

    while (!path.empty())
    {
      if (path.consume_front("$${"))
      {
        expanded += "${";
        continue;
      }

      if (!path.consume_front("${"))
      {
        expanded += path.front();
        path = path.drop_front();
        continue;
      }

      auto const end = path.find('}');
      auto const name = path.take_front(end);

      if (end == llvm::StringRef::npos || name.empty() || llvm::isDigit(name.front()) ||
          !llvm::all_of(name, [](char ch) { return llvm::isAlnum(ch) || ch == '_'; }))
      {
        return llvm::createStringError("invalid environment variable reference; expected ${NAME}");
      }

      auto const optValue = llvm::sys::Process::GetEnv(name);

      if (!optValue || optValue->empty())
      {
        return llvm::createStringError(llvm::Twine{"environment variable '"} + name + "' is unset or empty");
      }

      expanded += *optValue;
      path = path.drop_front(end + 1);
    }

    return expanded;
  }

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
