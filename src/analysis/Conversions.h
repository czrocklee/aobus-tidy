// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

namespace clang
{
  class ASTContext;
  class Expr;
  class QualType;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Whether an argument might convert implicitly to the type of a parameter. Constraints aren't evaluated, so a yes
  /// can be wrong, but a no is certain. The parameter can depend on a template, as in f(List<T> const&). Deduction
  /// considers only the type of the argument and its bases. An argument such as List<T> is assumed to have no bases or
  /// conversions.
  bool canPassArgument(QualType source, QualType parameter);

  /// Also considers null pointer constants and the bases of a dependent class template's primary definition.
  bool canPassArgument(Expr const& argument, QualType parameter, ASTContext& context);
} // namespace clang::tidy::aobus
