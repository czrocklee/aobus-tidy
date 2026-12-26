// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "analysis/Equivalence.h"

#include <clang/AST/ASTTypeTraits.h>
#include <llvm/ADT/SmallVector.h>

#include <cstdint>

namespace clang
{
  class ASTContext;
  class Expr;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Another way to write an initialization of the same type from the same arguments.
  enum class InitializationForm : std::uint8_t
  {
    /// T{x}
    Braces,
    /// T(x)
    Parentheses,
    /// Without the template arguments of the type, but otherwise as written: C x(y); instead of C<T> x(y);
    DeducedType,
  };

  /// Whether an initialization would do the same in another form. Accepts a VarDecl, CXXCtorInitializer, CXXNewExpr,
  /// CXXFunctionalCastExpr or CXXTemporaryObjectExpr. Unknown if a type depends on a template parameter, or if braces
  /// could narrow a value or change observable argument order. See isEquivalent for what is compared and SemaQuery for
  /// when to ask.
  Equivalence compareInitialization(DynTypedNode const& initialization, InitializationForm form, ASTContext& context);

  /// The arguments in the parentheses of an initializer, without default arguments.
  llvm::SmallVector<Expr const*, 2> initializationArguments(Expr const& initializer);
} // namespace clang::tidy::aobus
