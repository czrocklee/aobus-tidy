// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/Decl.h>
#include <clang/Basic/LLVM.h>

namespace clang::tidy::aobus
{
  // Compares a configured name such as ::lib::Type. Inline namespaces are optional in it.
  bool hasQualifiedName(NamedDecl const& declaration, StringRef name);
  bool hasAnyQualifiedName(NamedDecl const& declaration, ArrayRef<StringRef> names);

  // String comparison ignores only a leading :: in the configured names, not inline namespaces.
  bool containsQualifiedName(ArrayRef<StringRef> names, StringRef qualifiedName);
} // namespace clang::tidy::aobus
