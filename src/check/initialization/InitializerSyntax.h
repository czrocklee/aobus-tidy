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

  /// Whether the declared type uses the name of the variable, as in 'Value Value{1}'. In 'auto Value = Value{1}', that
  /// name would mean the variable itself.
  bool containsOwnName(VarDecl const& variable);

  /// Whether the initializer of an aggregate can bind a reference member to a temporary. Only braces around the
  /// initializers of a variable keep that temporary alive.
  bool canExtendTemporary(Expr const& initializer);

  /// Whether braces are a readable replacement for parentheses. They hide whether std::vector(3) is a count and whether
  /// std::vector(other) copies the other vector or holds it.
  bool canSuggestBraces(QualType type, Expr const& initializer);

  /// Whether braces could narrow an argument in some instantiation of type(args), which is still unresolved.
  bool canNarrowInTemplate(QualType type, ParenListExpr const& list, ASTContext const& context);

  /// Whether type{args} would do the same as the unresolved initialization type(args) in every instantiation.
  bool canUseBracesInTemplate(QualType type, Expr const& initializer, ASTContext const& context);
} // namespace clang::tidy::aobus
