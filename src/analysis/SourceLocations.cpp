// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#include "SourceLocations.h"

#include <clang-tidy/FileExtensionsSet.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Path.h>

namespace clang::tidy::aobus
{
  bool isHeaderMainFile(SourceManager const& sources, FileExtensionsSet const& extensions)
  {
    auto const start = sources.getLocForStartOfFile(sources.getMainFileID());
    auto extension = llvm::sys::path::extension(sources.getFilename(start));
    // As in clang-tidy's getFileExtension, an empty entry matches a trailing dot, not a name without a dot.
    return extension.consume_front(".") &&
           llvm::any_of(extensions, [extension](llvm::StringRef entry) { return extension.equals_insensitive(entry); });
  }

  bool isUserFileLocation(SourceLocation location, SourceManager const& sources)
  {
    return location.isValid() && location.isFileID() && !sources.isInSystemHeader(location);
  }
} // namespace clang::tidy::aobus
