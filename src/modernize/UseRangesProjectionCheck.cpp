// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseRangesProjectionCheck.h"

#include "AlgorithmHelpers.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Stmt.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  void UseRangesProjectionCheck::registerMatchers(MatchFinder* finder)
  {
    auto const predicate = varDecl(hasAnyName("::std::ranges::any_of",
                                              "::std::ranges::all_of",
                                              "::std::ranges::none_of",
                                              "::std::ranges::find_if",
                                              "::std::ranges::find_if_not",
                                              "::std::ranges::count_if"));
    auto const ordering = varDecl(hasAnyName("::std::ranges::sort",
                                             "::std::ranges::stable_sort",
                                             "::std::ranges::is_sorted",
                                             "::std::ranges::min_element",
                                             "::std::ranges::max_element"));
    auto const transform = varDecl(hasName("::std::ranges::transform"));
    // With default arguments hidden, a written projection adds an argument and rules out the call.
    auto const unary = lambdaExpr().bind("unary");
    auto const call = cxxOperatorCallExpr(
      hasOverloadedOperatorName("()"),
      anyOf(
        allOf(argumentCountIs(3), hasArgument(0, declRefExpr(to(predicate))), hasArgument(2, unary)),
        allOf(argumentCountIs(4), hasArgument(0, declRefExpr(to(transform))), hasArgument(3, unary)),
        allOf(
          argumentCountIs(3), hasArgument(0, declRefExpr(to(ordering))), hasArgument(2, lambdaExpr().bind("binary")))));
    finder->addMatcher(traverse(TK_IgnoreUnlessSpelledInSource, call), this);
  }

  namespace
  {
    bool isParameterReference(Expr const* object, ParmVarDecl const* parameter)
    {
      auto const* ref = dyn_cast<DeclRefExpr>(object->IgnoreParenImpCasts());
      return ref != nullptr && ref->getDecl() == parameter && parameter->getType()->isLValueReferenceType() &&
             parameter->getType().getNonReferenceType().isConstQualified();
    }

    FieldDecl const* projectedField(Expr const* expr, ParmVarDecl const* parameter)
    {
      auto const* member = dyn_cast<MemberExpr>(expr->IgnoreParenImpCasts());

      if (member == nullptr || member->isArrow() || !isParameterReference(member->getBase(), parameter))
      {
        return nullptr;
      }

      auto const* field = dyn_cast<FieldDecl>(member->getMemberDecl());
      return field != nullptr && !field->isBitField() && !field->getType()->isReferenceType() ? field : nullptr;
    }

    bool isMethodProjection(Expr const* expr, ParmVarDecl const* parameter)
    {
      auto const* call = dyn_cast<CXXMemberCallExpr>(expr);

      if (call == nullptr || call->getNumArgs() != 0 ||
          !isParameterReference(call->getImplicitObjectArgument(), parameter))
      {
        return false;
      }

      auto const* method = call->getMethodDecl();
      return method != nullptr && method->isConst() && method->getIdentifier() != nullptr &&
             method->getParent()->lookup(method->getDeclName()).isSingleResult();
    }
  } // namespace

  void UseRangesProjectionCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* unary = result.Nodes.getNodeAs<LambdaExpr>("unary");
    auto const* lambda = unary != nullptr ? unary : result.Nodes.getNodeAs<LambdaExpr>("binary");
    auto const* method = lambda->getCallOperator();
    auto const* body = dyn_cast<CompoundStmt>(lambda->getBody());

    if (!algorithm::isFileSpelled(*lambda) || lambda->isGenericLambda() || lambda->capture_size() != 0 ||
        method->getNumParams() != (unary != nullptr ? 1U : 2U) || body == nullptr || body->size() != 1)
    {
      return;
    }

    auto const* ret = dyn_cast<ReturnStmt>(body->body_front());

    if (ret == nullptr || ret->getRetValue() == nullptr)
    {
      return;
    }

    auto const* value = ret->getRetValue()->IgnoreParenImpCasts();

    if (!ASTContext::hasSameUnqualifiedType(value->getType(), method->getReturnType()))
    {
      return;
    }

    auto const* first = method->getParamDecl(0);

    if (unary != nullptr)
    {
      if (projectedField(value, first) != nullptr || isMethodProjection(value, first))
      {
        diag(lambda->getBeginLoc(), "use a projection instead of a single-argument lambda");
      }

      return;
    }

    auto const* less = dyn_cast<BinaryOperator>(value);

    if (less == nullptr || less->getOpcode() != BO_LT)
    {
      return;
    }

    if (auto const* field = projectedField(less->getLHS(), first);
        field != nullptr && field->getType()->isArithmeticType() &&
        field == projectedField(less->getRHS(), method->getParamDecl(1)))
    {
      diag(lambda->getBeginLoc(), "use std::ranges::less with a projection instead of a double-argument lambda");
    }
  }
} // namespace clang::tidy::aobus
