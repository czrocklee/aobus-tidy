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
  /// Whether an implicit conversion might exist. Constraints aren't evaluated,
  /// so a yes can be wrong, but a no is certain.
  bool canConvertImplicitly(QualType source, QualType target);

  /// The same for an expression as written. Zero can also become a null pointer.
  bool canConvertImplicitly(Expr const& source, QualType target, ASTContext const& context);

  /// Whether braces around the source of this implicit conversion would be ill-formed.
  bool isNarrowingConversion(Expr const& converted, ASTContext const& context);
} // namespace clang::tidy::aobus
