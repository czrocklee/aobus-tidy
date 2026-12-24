// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <llvm/ADT/StringRef.h>

namespace clang
{
  class CallExpr;
  class DeclRefExpr;
  class SourceManager;
} // namespace clang

namespace clang::tidy::aobus
{
  // CheckedFunctions narrows diagnostics, not the set of names reserved for std::.
  bool isCStandardLibraryFunction(llvm::StringRef name);

  // The caller's matcher checks C linkage. A declaration outside the main file
  // is our proxy for an external API, including declarations in project headers.
  DeclRefExpr const* externalCReference(CallExpr const& call, SourceManager const& sm);
} // namespace clang::tidy::aobus
