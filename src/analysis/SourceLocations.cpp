// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#include "SourceLocations.h"

#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>

namespace clang::tidy::aobus
{
  bool isUserFileLocation(SourceLocation location, SourceManager const& sources)
  {
    return location.isValid() && location.isFileID() && !sources.isInSystemHeader(location);
  }
} // namespace clang::tidy::aobus
