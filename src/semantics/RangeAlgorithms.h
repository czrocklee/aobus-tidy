// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "Equivalence.h"

#include <cstdint>

namespace clang
{
  class ASTContext;
  class CallExpr;
  class Expr;
  class ValueDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  /// What an algorithm of std::ranges gets instead of a lambda.
  enum class ProjectionForm : std::uint8_t
  {
    Predicate, ///< A pointer to a member, as in any_of(range, &T::member).
    Ordering,  ///< A comparison and a pointer to a member, as in sort(range, std::ranges::less{}, &T::member).
  };

  /// Whether `end`, a call such as `range.end()` or `std::end(range)`, calls the same function as the algorithms of
  /// std::ranges do to find the end of the range. The caller makes sure that both use the same object.
  Equivalence compareWithRangeEnd(CallExpr const& end, Expr const& range, ASTContext const& context);

  /// Whether the algorithm that `call` calls accepts a pointer to the member instead of the lambda.
  bool acceptsProjection(CallExpr const& call,
                         Expr const& lambda,
                         ValueDecl const& member,
                         ProjectionForm form,
                         ASTContext const& context);
} // namespace clang::tidy::aobus
