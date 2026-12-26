// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#pragma once

#include <llvm/ADT/ArrayRef.h>

#include <string>

namespace clang
{
  class ASTContext;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Checks whether a standard library container or similar object has an incomplete class from `classNames` as an
  /// element. The standard seldom allows this, and not every library diagnoses it.
  bool hasIncompleteElements(ASTContext const& context, llvm::ArrayRef<std::string> classNames);
} // namespace clang::tidy::aobus
