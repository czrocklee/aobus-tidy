// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "analysis/Equivalence.h"

namespace clang
{
  class ASTContext;
  class CallExpr;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Whether the function that the call selects can depend on a template parameter.
  bool isTypeDependentCall(CallExpr const& call);

  /// Whether the call would select the same function with the qualifier ::. A function that differs only in the types
  /// of its pointer parameters counts as the same, such as the overloads of strchr. Unknown for a type-dependent
  /// call and for a name that is not declared there. See SemaQuery for when to ask.
  Equivalence compareWithGlobalCall(CallExpr const& call, ASTContext const& context);

  /// The same for the qualifier std::.
  Equivalence compareWithStdCall(CallExpr const& call, ASTContext const& context);
} // namespace clang::tidy::aobus
