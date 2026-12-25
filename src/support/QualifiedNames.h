// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/Decl.h>
#include <clang/AST/DeclarationName.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLFunctionalExtras.h>

namespace clang
{
  class ASTContext;
} // namespace clang

namespace clang::tidy::aobus
{
  // Compares a configured name such as ::lib::Type. Inline namespaces are optional in it.
  bool hasQualifiedName(NamedDecl const& declaration, StringRef name);
  bool hasAnyQualifiedName(NamedDecl const& declaration, ArrayRef<StringRef> names);

  // Whether a namespace of this translation unit other than std, the global one or a friend declaration has a matching
  // declaration with this name. Argument-dependent lookup could find it for some type.
  bool hasNamespaceMember(ASTContext const& context,
                          DeclarationName name,
                          llvm::function_ref<bool(NamedDecl const&)> predicate);
} // namespace clang::tidy::aobus
