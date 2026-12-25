// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

namespace clang
{
  class ASTContext;
  class CXXRecordDecl;
  class Expr;
  class ParenListExpr;
  class QualType;
  class Stmt;
  class VarDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  /// For a dependent specialization, this can be the primary template's record,
  /// not the specialization that instantiation will select.
  CXXRecordDecl const* sourceKnownRecord(QualType type);

  /// Checks constructor signatures, not viability for a particular initializer.
  bool hasInitializerListConstructor(CXXRecordDecl const& record);

  /// Whether a variable refers to itself, for example in its initializer. There, a deduced type is not known yet.
  bool containsReferenceTo(VarDecl const& variable, Stmt const& statement);

  /// Whether an argument is a braced list without a type of its own, as in T({1, 2}).
  bool isBracedList(Expr const& argument);

  /// Whether the initializer of an aggregate can bind a reference member to a temporary. Only braces around the
  /// initializers of a variable keep that temporary alive.
  bool canExtendTemporary(Expr const& initializer);

  /// Whether T{} avoids constructors and destructors that T() may call but an aggregate's user may not.
  bool canInitializeFromEmptyBraces(CXXRecordDecl const& record);

  /// Whether braces could narrow an argument in some instantiation of type(args), which is still unresolved.
  bool canNarrowInTemplate(QualType type, ParenListExpr const& list, ASTContext const& context);

  /// Whether type{args} would do the same as the resolved initialization type(args).
  /// A count or a range stays in parentheses even if no list constructor accepts it.
  bool canUseBraces(QualType type, Expr const& initializer, ASTContext const& context);
} // namespace clang::tidy::aobus
