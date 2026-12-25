// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ExpressionSorter.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/ExprConcepts.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/StmtCXX.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/TypeLoc.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLFunctionalExtras.h>

#include <utility>

namespace clang::tidy::aobus
{
  namespace
  {
    // The value matters here, but the operand does not run.
    bool hasUnevaluatedOperand(Stmt const& statement)
    {
      auto const* lambda = dyn_cast<LambdaExpr>(&statement);
      return (lambda != nullptr && lambda->isGenericLambda()) || isa<ConstantExpr,
                                                                     UnaryExprOrTypeTraitExpr,
                                                                     CXXNoexceptExpr,
                                                                     CXXTypeidExpr,
                                                                     RequiresExpr,
                                                                     ConceptSpecializationExpr,
                                                                     TypeTraitExpr>(statement);
    }
  } // namespace

  bool ExpressionSorter::TraverseDecl(Decl* declaration)
  {
    if (declaration == nullptr ||
        (!_handlers.shouldVisitTemplates && (isa<TemplateDecl>(declaration) || declaration->isTemplated())))
    {
      return true;
    }

    if (isa<DeclaratorDecl>(declaration))
    {
      _handlers.onOrdinaryPlace(declaration->getLocation());
    }

    return tryTraversing(
      false,
      [&]
      {
        // The base class omits this condition.
        auto const* function = dyn_cast<FunctionDecl>(declaration);
        return TraverseStmt(function != nullptr ? ExplicitSpecifier::getFromDecl(function).getExpr() : nullptr) &&
               RecursiveASTVisitor::TraverseDecl(declaration);
      });
  }

  bool ExpressionSorter::TraverseTypeLoc(TypeLoc type, bool withQualifier)
  {
    if (!type.isNull())
    {
      _handlers.onOrdinaryPlace(type.getBeginLoc());
      _handlers.onOrdinaryPlace(type.getNonElaboratedBeginLoc());
    }

    return tryTraversing(false, [&] { return RecursiveASTVisitor::TraverseTypeLoc(type, withQualifier); });
  }

  bool ExpressionSorter::TraverseTemplateArgumentLoc(TemplateArgumentLoc const& argument)
  {
    return tryTraversing(false, [&] { return RecursiveASTVisitor::TraverseTemplateArgumentLoc(argument); });
  }

  bool ExpressionSorter::TraverseFieldDecl(FieldDecl* field)
  {
    TraverseStmt(field->getBitWidth());

    for (auto* attribute : field->attrs())
    {
      TraverseAttr(attribute);
    }

    return TraverseTypeLoc(field->getTypeSourceInfo()->getTypeLoc()) &&
           (!field->hasInClassInitializer() ||
            tryTraversing(true, [&] { return TraverseStmt(field->getInClassInitializer()); }));
  }

  bool ExpressionSorter::TraverseVarDecl(VarDecl* variable)
  {
    for (auto* attribute : variable->attrs())
    {
      TraverseAttr(attribute);
    }

    return TraverseTypeLoc(variable->getTypeSourceInfo()->getTypeLoc()) &&
           tryTraversing(true, [&] { return TraverseStmt(variable->getInit()); });
  }

  bool ExpressionSorter::TraverseConstructorInitializer(CXXCtorInitializer* initializer)
  {
    return tryTraversing(true, [&] { return RecursiveASTVisitor::TraverseConstructorInitializer(initializer); });
  }

  bool ExpressionSorter::TraverseStmt(Stmt* statement)
  {
    if (statement == nullptr)
    {
      return true;
    }

    auto const* expression = dyn_cast<Expr>(statement);

    // The body of a function is the only statement in a declaration that is no expression.
    if (!_isEvaluated && expression != nullptr)
    {
      _handlers.onDecidingExpression(*expression);
      return true;
    }

    _handlers.onOrdinaryPlace(statement->getBeginLoc());

    if (expression != nullptr)
    {
      _handlers.onOrdinaryPlace(expression->getExprLoc());
    }

    return hasUnevaluatedOperand(*statement) ||
           tryTraversing(true, [&] { return RecursiveASTVisitor::TraverseStmt(statement); });
  }

  bool ExpressionSorter::tryTraversing(bool isEvaluated, llvm::function_ref<bool()> function)
  {
    bool const wasEvaluated = std::exchange(_isEvaluated, isEvaluated);
    bool const result = function();
    _isEvaluated = wasEvaluated;
    return result;
  }
} // namespace clang::tidy::aobus
