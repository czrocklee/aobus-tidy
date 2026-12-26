// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#pragma once

namespace clang
{
  class SourceLocation;
  class SourceManager;
} // namespace clang

namespace clang::tidy::aobus
{
  /// A valid file location outside system headers. Macro expansions, including arguments, do not qualify.
  bool isUserFileLocation(SourceLocation location, SourceManager const& sources);
} // namespace clang::tidy::aobus
