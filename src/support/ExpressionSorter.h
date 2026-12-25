// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/STLFunctionalExtras.h>

namespace clang
{
  class CXXCtorInitializer;
  class Decl;
  class Expr;
  class FieldDecl;
  class Stmt;
  class TemplateArgumentLoc;
  class TypeLoc;
  class VarDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  /// What to do with the code of a declaration.
  struct CodeHandlers final
  {
    /// Gets each whole expression that decides about a type, a layout or a declaration, such as the size of an array or
    /// bit-field, a constraint, a template argument, or the condition of noexcept, explicit or alignas.
    llvm::function_ref<void(Expr const&)> onDecidingExpression;
    /// Gets the places of all other code: the names and types of variables, and each statement and expression that
    /// runs. This leaves out the operands of sizeof, noexcept or a requirement.
    llvm::function_ref<void(SourceLocation)> onOrdinaryPlace;
    bool shouldVisitTemplates = true;
  };

  /// Sorts the code that the source spells in a declaration.
  //
  // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
  class ExpressionSorter final : public RecursiveASTVisitor<ExpressionSorter>
  {
  public:
    explicit ExpressionSorter(CodeHandlers const& handlers)
      : _handlers{handlers}
    {
    }

    bool TraverseDecl(Decl* declaration);
    bool TraverseTypeLoc(TypeLoc type, bool withQualifier = true);
    bool TraverseTemplateArgumentLoc(TemplateArgumentLoc const& argument);
    bool TraverseFieldDecl(FieldDecl* field);
    bool TraverseVarDecl(VarDecl* variable);
    bool TraverseConstructorInitializer(CXXCtorInitializer* initializer);
    bool TraverseStmt(Stmt* statement);

  private:
    bool tryTraversing(bool isEvaluated, llvm::function_ref<bool()> function);

    CodeHandlers _handlers;
    bool _isEvaluated = false;
  };
} // namespace clang::tidy::aobus
