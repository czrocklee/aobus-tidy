// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/Decl.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>

namespace clang::tidy::aobus::function_naming
{
  /// Matches the canonical record or class template name. Callers decide whether
  /// to strip references: a borrowed task and a borrowed result have different rules.
  StringRef matchedTypeName(QualType type, ArrayRef<StringRef> names);

  bool isProjectOwnedNamedFunction(FunctionDecl const& function, SourceManager const& sourceManager);

  /// Maps redeclarations and instantiations to one canonical declaration for diagnostics.
  /// Check project ownership separately; the pattern may be in a system header.
  FunctionDecl const& sourceFunctionDeclaration(FunctionDecl const& function);

  /// Returns whether a function name is fixed by an external framework contract.
  bool isFrameworkRequiredFunction(FunctionDecl const& function, SourceManager const& sourceManager);
} // namespace clang::tidy::aobus::function_naming
