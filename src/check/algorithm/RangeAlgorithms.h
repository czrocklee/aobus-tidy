// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "analysis/Equivalence.h"

#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/StringRef.h>

#include <cstdint>

namespace clang
{
  class ASTContext;
  class CallExpr;
  class Expr;
  class LambdaExpr;
  class QualType;
  class ValueDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  /// What an algorithm of std::ranges gets instead of a lambda.
  enum class ProjectionForm : std::uint8_t
  {
    Predicate, ///< A pointer to a member, as in any_of(range, &T::member).
    Transform, ///< A unary operation, as in transform(range, output, &T::member).
    Ordering,  ///< A comparison and a pointer to a member, as in sort(range, std::ranges::less{}, &T::member).
  };

  /// Whether the search comparison still works with the algorithm's named iterator and sentinel. For contains,
  /// also check the final comparison of the returned iterator with the sentinel.
  bool hasStableSearchComparison(Expr const& comparison, CallExpr const& end, bool usesCend, bool contains);

  /// Whether `end`, a call such as `range.end()` or `std::end(range)`, calls the same function as the algorithms of
  /// std::ranges do to find the end of the range. The caller makes sure that both use the same object.
  Equivalence compareWithRangeEnd(CallExpr const& end, Expr const& range, ASTContext const& context);

  /// Type of *it, including cv-qualifiers, for a known multipass range. Unknown if shortening the traversal could
  /// skip a user-defined iterator operation.
  QualType countElementType(Expr const& range, ASTContext const& context);

  /// Whether std::ranges::min or max accepts the range with the original comparison and projection.
  bool acceptsExtremum(Expr const& range,
                       llvm::ArrayRef<Expr const*> callables,
                       llvm::StringRef name,
                       ASTContext const& context);

  /// Whether the algorithm that `call` calls accepts a pointer to the member instead of the lambda.
  bool acceptsProjection(CallExpr const& call, LambdaExpr const& lambda, ValueDecl const& member, ProjectionForm form);
} // namespace clang::tidy::aobus
