// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#pragma once

#include <clang/AST/Type.h>
#include <llvm/ADT/STLFunctionalExtras.h>

namespace clang
{
  class FunctionDecl;
  class TemplateDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Whether naming a specialization accepts incomplete class arguments. A constraint, a default argument or an
  /// alias such as Bytes<sizeof(T)> can look into them.
  bool acceptsIncompleteArguments(TemplateDecl const& declaration);

  /// Whether an object of this type can be declared if the class arguments of its template are incomplete. The type
  /// itself must not contain them by value. The predicate names templates that the caller handles.
  bool acceptsIncompleteInstantiation(QualType type, llvm::function_ref<bool(TemplateDecl const&)> isTrusted);

  /// Without a visible body, constraints or expressions to instantiate, only the call itself can need a definition.
  bool isOpaqueTemplate(FunctionDecl const& function);

  /// Whether overload resolution for this name accepts incomplete classes. It substitutes the arguments in each
  /// template, even if it then selects another function.
  bool hasOnlyIndependentOverloads(FunctionDecl const& function);
} // namespace clang::tidy::aobus
