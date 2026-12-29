// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseRangesMinMaxCheck.h"

#include "AlgorithmMatch.h"
#include "RangeAlgorithms.h"
#include "analysis/ClassFinder.h"
#include "analysis/QualifiedNames.h"
#include "analysis/ValueTypes.h"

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

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  void UseRangesMinMaxCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;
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

    // A well-formed call can still select a different overload when the search used cbegin() on a mutable range.
    bool isInterchangeable(Expr const* argument)
    {
      if (argument->isDefaultArgument())
      {
        return true;
      }

      auto type = argument->getType().getNonReferenceType().getCanonicalType();

      // std::ref and std::cref forward the element's qualifiers to the wrapped overload set.
      if (auto const [wrapper, arguments] = getSpecialization(type);
          wrapper != nullptr && hasQualifiedName(*wrapper, "std::reference_wrapper"))
      {
        type = typeArgumentAt(arguments, 0);

        if (type.isNull())
        {
          return false;
        }
      }

      if (auto const callee = type->isPointerType() ? type->getPointeeType() : type; callee->isFunctionProtoType())
      {
        return llvm::all_of(callee->castAs<FunctionProtoType>()->param_types(), acceptsAnyConstness);
      }

      auto const* record = type->getAsCXXRecordDecl();

      if (record == nullptr)
      {
        return type->isMemberPointerType();
      }

      if (hasAnyQualifiedName(
            *record, {"std::less", "std::greater", "std::ranges::less", "std::ranges::greater", "std::identity"}))
      {
        return true;
      }

      auto const operators = record->lookup(record->getASTContext().DeclarationNames.getCXXOperatorName(OO_Call));
      auto const* function =
        operators.isSingleResult() ? operators.front()->getUnderlyingDecl()->getAsFunction() : nullptr;
      return function != nullptr &&
             llvm::all_of(function->parameters(),
                          [](ParmVarDecl const* parameter) { return acceptsAnyConstness(parameter->getType()); });
    }

    bool canUseExtremum(CallExpr const& call, StringRef name, ASTContext& context)
    {
      auto const isObject = isa<CXXOperatorCallExpr>(call);

      // Explicit template arguments can convert the comparator or make a mutable iterator const.
      if (!isObject)
      {
        auto const* reference = dyn_cast<DeclRefExpr>(call.getCallee()->IgnoreParenImpCasts());

        if (reference == nullptr || reference->hasExplicitTemplateArgs())
        {
          return false;
        }
      }

      auto const arguments = llvm::ArrayRef{call.getArgs(), call.getNumArgs()}.drop_front(isObject ? 1 : 0);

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

      if (auto const* last = algorithm::endRange(*arguments[1]);
          first == nullptr || last == nullptr || !algorithm::isMultipassRange(*first->IgnoreParenImpCasts(), context) ||
          !algorithm::isStableRange(*first, last))
      {
        return false;
      }

      auto const callables = arguments.drop_front(2);

      // std::begin<const int>(items) can add const just as std::cbegin(items) does.
      bool const addsConst =
        first->getType().isConstQualified() && !first->IgnoreParenImpCasts()->getType().isConstQualified();

      if ((addsConst || algorithm::isConstBegin(*arguments[0])) && !llvm::all_of(callables, isInterchangeable))
      {
        return false;
      }

      // Unlike std::min_element, ranges::min requires an indirect strict weak order even on a const range.
      return callables.empty() || callables.front()->isDefaultArgument() ||
             acceptsExtremum(*first, callables, name, context);
    }
  } // namespace

  void UseRangesMinMaxCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* root = result.Nodes.getNodeAs<Expr>("dereference");

    if (algorithm::isEditable(*root, *result.SourceManager))
    {
      _candidates.push_back(result.Nodes);
    }
  }

  void UseRangesMinMaxCheck::onEndOfTranslationUnit()
  {
    for (auto const& nodes : _candidates)
    {
      auto const* algorithm = nodes.getNodeAs<NamedDecl>("algorithm");

      if (bool const isMin = algorithm->getName() == "min_element";
          canUseExtremum(*nodes.getNodeAs<CallExpr>("element"), isMin ? "min" : "max", algorithm->getASTContext()))
      {
        diag(nodes.getNodeAs<Expr>("dereference")->getBeginLoc(),
             "use std::ranges::%select{min|max}0 instead of dereferencing %select{min|max}0_element")
          << (isMin ? 0 : 1);
      }
    }

    _candidates.clear();
  }
} // namespace clang::tidy::aobus
