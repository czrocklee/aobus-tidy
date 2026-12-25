// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/Decl.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/SmallVector.h>

namespace clang
{
  class CallExpr;
} // namespace clang

namespace clang::tidy::aobus::function_naming
{
  /// Matches the canonical record or class template name. Callers decide whether
  /// to strip references: a borrowed task and a borrowed result have different rules.
  StringRef matchedTypeName(QualType type, ArrayRef<StringRef> names);

  bool isProjectOwnedNamedFunction(FunctionDecl const& function, SourceManager const& sourceManager);

  /// Maps redeclarations and instantiations to one canonical declaration for diagnostics.
  /// Check project ownership separately; the pattern may be in a system header.
  FunctionDecl const& sourceFunctionDeclaration(FunctionDecl const& function);

  /// Returns the functions that a call names. The list does not include functions that only
  /// argument-dependent lookup finds; hasOpenCandidates says whether it can add some.
  struct CallCandidates final
  {
    llvm::SmallVector<FunctionDecl const*> functions;
    bool hasOpenCandidates = false;
  };
  CallCandidates callCandidates(CallExpr const& call);

  /// Returns whether something else fixes the name: an external framework, the language or a primary template.
  bool hasRequiredName(FunctionDecl const& function, SourceManager const& sourceManager);
} // namespace clang::tidy::aobus::function_naming
