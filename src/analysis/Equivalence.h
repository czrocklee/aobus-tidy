// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <cstdint>

namespace clang
{
  class Expr;
} // namespace clang

namespace clang::tidy::aobus
{
  /// How another spelling of an expression compares to the one in the source. Only Same allows a check to suggest it.
  enum class Equivalence : std::uint8_t
  {
    Same,
    Different,
    /// Clang cannot tell, for example because the expression depends on a template parameter.
    Unknown,
  };

  /// Whether two analyzed expressions apply the same constructors, conversions and functions to the same source
  /// expressions, and clear the same members. Both must share the nodes of these source expressions, see
  /// SemaQuery::writtenArgument. A form that the comparison does not know counts as different.
  ///
  /// It does not consider how long temporaries live, or how often a program reads a volatile object.
  bool isEquivalent(Expr const& before, Expr const& after);
} // namespace clang::tidy::aobus
