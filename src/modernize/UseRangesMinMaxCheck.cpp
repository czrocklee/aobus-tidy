// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseRangesMinMaxCheck.h"

#include "AlgorithmHelpers.h"

#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/OperatorKinds.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLExtras.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  void UseRangesMinMaxCheck::registerMatchers(MatchFinder* finder)
  {
    auto const function =
      callee(functionDecl(hasAnyName("::std::min_element", "::std::max_element")).bind("algorithm"));
    auto const object = hasArgument(
      0,
      declRefExpr(
        to(varDecl(hasAnyName("::std::ranges::min_element", "::std::ranges::max_element")).bind("algorithm"))));
    auto const element =
      callExpr(anyOf(function, cxxOperatorCallExpr(hasOverloadedOperatorName("()"), object))).bind("element");
    auto const operand = hasUnaryOperand(ignoringParenImpCasts(element));
    // ranges::min/max copy the value. Don't change the identity of a reference,
    // require copying a noncopyable element, or assume a proxy is the value type.
    auto const number = qualType(anyOf(isInteger(), realFloatingPointType()));
    auto const variable = varDecl(hasType(number));
    auto const byValue = anyOf(hasParent(variable),
                               hasParent(initListExpr(hasParent(variable))),
                               hasParent(returnStmt(forCallable(functionDecl(returns(number))))));
    auto const value = allOf(operand, hasType(number), byValue);
    finder->addMatcher(
      traverse(TK_IgnoreUnlessSpelledInSource, unaryOperator(hasOperatorName("*"), value).bind("dereference")), this);
    finder->addMatcher(
      traverse(TK_IgnoreUnlessSpelledInSource,
               cxxOperatorCallExpr(hasOverloadedOperatorName("*"), argumentCountIs(1), value).bind("dereference")),
      this);
  }

  namespace
  {
    // Whether a parameter gets the same type from a constant element as from a mutable one. A reference to
    // non-const accepts only one of them.
    bool acceptsAnyConstness(QualType parameter)
    {
      return !parameter->isReferenceType() || parameter.getNonReferenceType().isConstQualified();
    }

    // Whether a callable treats the elements alike in ranges::min. This needs a comparator's result to convert
    // implicitly to bool, and passes the elements of a mutable range as such even if the search used cbegin().
    bool isInterchangeable(Expr const& argument, bool needsBool, bool isConstSearch)
    {
      auto const type = argument.getType().getNonReferenceType().getCanonicalType();

      if (auto const callee = type->isPointerType() ? type->getPointeeType() : type; callee->isFunctionProtoType())
      {
        auto const* prototype = callee->castAs<FunctionProtoType>();
        return (!needsBool || prototype->getReturnType().getNonReferenceType()->isScalarType()) &&
               (!isConstSearch || llvm::all_of(prototype->param_types(), acceptsAnyConstness));
      }

      auto const* record = type->getAsCXXRecordDecl();

      if (record == nullptr || record->isInStdNamespace())
      {
        return record != nullptr || type->isMemberPointerType();
      }

      auto const operators = record->lookup(record->getASTContext().DeclarationNames.getCXXOperatorName(OO_Call));
      auto const returnsScalar = [](FunctionDecl const* function)
      { return function->getReturnType().getNonReferenceType()->isScalarType(); };

      return !operators.empty() && (!isConstSearch || operators.isSingleResult()) &&
             llvm::all_of(
               operators,
               [&](NamedDecl const* found)
               {
                 auto const* function = found->getUnderlyingDecl()->getAsFunction();
                 auto const* pattern = function->getDescribedFunctionTemplate();
                 return (!needsBool || (pattern != nullptr ? llvm::all_of(pattern->specializations(), returnsScalar)
                                                           : returnsScalar(function))) &&
                        (!isConstSearch || llvm::all_of(function->parameters(),
                                                        [](ParmVarDecl const* parameter)
                                                        { return acceptsAnyConstness(parameter->getType()); }));
               });
    }

    bool isWholeRangeSearch(CallExpr const& call, ASTContext& context)
    {
      auto const isObject = isa<CXXOperatorCallExpr>(call);
      auto const arguments = llvm::ArrayRef{call.getArgs(), call.getNumArgs()}.drop_front(isObject ? 1 : 0);
      auto const areInterchangeable = [&](llvm::ArrayRef<Expr const*> callables, bool isConstSearch)
      {
        return llvm::all_of(
          callables,
          [&](Expr const* callable)
          { return isa<CXXDefaultArgExpr>(callable) || isInterchangeable(*callable, !isObject, isConstSearch); });
      };

      // The range is evaluated once in both forms, so it can be any expression.
      if (isObject && algorithm::isMultipassRange(*arguments[0], context))
      {
        return true;
      }

      if (arguments.size() < 2)
      {
        return false;
      }

      auto const* first = algorithm::beginRange(*arguments[0]);
      auto const* last = algorithm::endRange(*arguments[1]);
      return first != nullptr && last != nullptr &&
             algorithm::isMultipassRange(*first->IgnoreParenImpCasts(), context) &&
             algorithm::isStableRange(*first, last) &&
             areInterchangeable(arguments.drop_front(2), algorithm::isConstBegin(*arguments[0]));
    }
  } // namespace

  void UseRangesMinMaxCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* root = result.Nodes.getNodeAs<Expr>("dereference");

    if (!algorithm::isEditable(*root, *result.SourceManager) ||
        !isWholeRangeSearch(*result.Nodes.getNodeAs<CallExpr>("element"), *result.Context))
    {
      return;
    }

    bool const isMin = result.Nodes.getNodeAs<NamedDecl>("algorithm")->getName() == "min_element";
    diag(root->getBeginLoc(), "use std::ranges::%select{min|max}0 instead of dereferencing %select{min|max}0_element")
      << (isMin ? 0 : 1);
  }
} // namespace clang::tidy::aobus
