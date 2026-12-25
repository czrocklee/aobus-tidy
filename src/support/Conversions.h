// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

namespace clang
{
  class QualType;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Whether an argument might convert implicitly to the type of a parameter. Constraints aren't evaluated, so a yes
  /// can be wrong, but a no is certain. The parameter can depend on a template, as in f(List<T> const&). Deduction
  /// considers only the type of the argument and its bases. An argument such as List<T> is assumed to have no bases or
  /// conversions.
  bool canPassArgument(QualType source, QualType parameter);
} // namespace clang::tidy::aobus
