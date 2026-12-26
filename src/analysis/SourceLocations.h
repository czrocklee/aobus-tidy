// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#pragma once

#include <clang-tidy/FileExtensionsSet.h>

namespace clang
{
  class SourceLocation;
  class SourceManager;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Matches the main file's extension against HeaderFileExtensions, ignoring case.
  bool isHeaderMainFile(SourceManager const& sources, FileExtensionsSet const& extensions);

  /// A valid file location outside system headers. Macro expansions, including arguments, do not qualify.
  bool isUserFileLocation(SourceLocation location, SourceManager const& sources);
} // namespace clang::tidy::aobus
