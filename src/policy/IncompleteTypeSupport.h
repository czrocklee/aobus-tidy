// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#pragma once

#include <llvm/ADT/ArrayRef.h>

#include <string>
#include <vector>

namespace clang
{
  class ASTContext;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Containers and similar objects of the standard library whose elements have one of these incomplete classes. The
  /// standard seldom allows them, and whoever uses the object needs the definition. Not every library notices.
  std::vector<std::string> findIncompleteElements(ASTContext const& context, llvm::ArrayRef<std::string> classNames);
} // namespace clang::tidy::aobus
