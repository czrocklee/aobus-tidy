// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseRangesProjectionCheck.h"

#include "AlgorithmMatch.h"
#include "RangeAlgorithms.h"
#include "analysis/Declarations.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Attr.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/AddressSpaces.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <clang/Basic/TargetCXXABI.h>
#include <clang/Basic/TargetInfo.h>
#include <llvm/ADT/STLExtras.h>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  void UseRangesProjectionCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;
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
    auto const transform = varDecl(hasName("::std::ranges::transform")).bind("transform");
    auto const range = expr(algorithm::multipassRange()).bind("range");
    // With default arguments hidden, a written projection adds an argument and rules out the call.
    auto const unary = lambdaExpr().bind("unary");
    auto const call = cxxOperatorCallExpr(
      hasOverloadedOperatorName("()"),
      hasArgument(1, range),
      anyOf(
        allOf(argumentCountIs(3), hasArgument(0, declRefExpr(to(predicate))), hasArgument(2, unary)),
        allOf(argumentCountIs(4), hasArgument(0, declRefExpr(to(transform))), hasArgument(3, unary)),
        allOf(
          argumentCountIs(3), hasArgument(0, declRefExpr(to(ordering))), hasArgument(2, lambdaExpr().bind("binary")))));
    finder->addMatcher(traverse(TK_IgnoreUnlessSpelledInSource, call.bind("call")), this);
  }

  namespace
  {
    bool isParameterReference(Expr const* object, ParmVarDecl const* parameter)
    {
      auto const* ref = dyn_cast<DeclRefExpr>(object->IgnoreParenImpCasts());
      return ref != nullptr && ref->getDecl() == parameter && parameter->getType()->isLValueReferenceType() &&
             parameter->getType().getNonReferenceType().isConstQualified();
    }

    // Invoking a data member pointer returns a reference, which a packed field might not be aligned for.
    bool isPacked(FieldDecl const& field, Expr const* object)
    {
      auto const type = field.getType();

      if (field.hasAttr<PackedAttr>() || type->isDependentType() || type->isIncompleteType())
      {
        return true;
      }

      auto const& context = field.getASTContext();
      auto const required = context.getTypeAlign(type.getCanonicalType());
      auto const defaultLimit = context.getLangOpts().PackStruct * context.getCharWidth();
      bool const packedByDefault = defaultLimit != 0 && defaultLimit < required;
      auto const& target = context.getTargetInfo();
      auto const packed = [required, packedByDefault, &target](QualType parent)
      {
        auto const* declaration = parent->getAsCXXRecordDecl();
        auto const* record = declaration != nullptr ? declaration->getDefinition() : nullptr;

        if (record == nullptr || record->hasAttr<PackedAttr>())
        {
          return true;
        }

        auto const* limit = record->getAttr<MaxFieldAlignmentAttr>();

        if (limit == nullptr)
        {
          return packedByDefault;
        }

        // Clang's Microsoft layout builder ignores pack overrides wider than a pointer.
        auto const alignment = limit->getAlignment();
        return alignment < required || (packedByDefault && target.getCXXABI().isMicrosoft() &&
                                        alignment > target.getPointerWidth(LangAS::Default));
      };

      // A packed intermediate class can shift a base even when the element itself is aligned.
      // Only the bases on the path to this field matter.
      while (auto const* cast = dyn_cast<ImplicitCastExpr>(object->IgnoreParens()))
      {
        if (llvm::any_of(cast->path(), [&](CXXBaseSpecifier const* base) { return packed(base->getType()); }))
        {
          return true;
        }

        object = cast->getSubExpr();
      }

      return context.getTypeAlign(type) < required || packed(object->getType());
    }

    FieldDecl const* projectedField(Expr const* expr, ParmVarDecl const* parameter)
    {
      auto const* member = dyn_cast<MemberExpr>(expr->IgnoreParenImpCasts());

      if (member == nullptr || member->isArrow() || !isParameterReference(member->getBase(), parameter))
      {
        return nullptr;
      }

      auto const* field = dyn_cast<FieldDecl>(member->getMemberDecl());
      return field != nullptr && !field->isBitField() && !field->getType()->isReferenceType() &&
                 !isPacked(*field, member->getBase())
               ? field
               : nullptr;
    }

    CXXMethodDecl const* projectedMethod(Expr const* expr, ParmVarDecl const* parameter)
    {
      auto const* call = dyn_cast<CXXMemberCallExpr>(expr);

      if (call == nullptr || call->getNumArgs() != 0 ||
          !isParameterReference(call->getImplicitObjectArgument(), parameter))
      {
        return nullptr;
      }

      auto const* method = call->getMethodDecl();

      // [namespace.std] does not generally permit taking the address of a library member function.
      if (method == nullptr || !method->isConst() || method->getIdentifier() == nullptr ||
          method->isFunctionTemplateSpecialization() || method->isImmediateFunction() || isFromStd(*method))
      {
        return nullptr;
      }

      auto const* member = dyn_cast<MemberExpr>(call->getCallee()->IgnoreParenImpCasts());
      // An explicit qualifier suppresses virtual dispatch; a member pointer does not.
      return member != nullptr && !(method->isVirtual() && member->hasQualifier()) &&
                 member->getFoundDecl().getDecl()->getDeclContext()->lookup(method->getDeclName()).isSingleResult()
               ? method
               : nullptr;
    }
  } // namespace

  void UseRangesProjectionCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* unary = result.Nodes.getNodeAs<LambdaExpr>("unary");
    auto const* lambda = unary != nullptr ? unary : result.Nodes.getNodeAs<LambdaExpr>("binary");
    auto const* method = lambda->getCallOperator();
    auto const* body = dyn_cast<CompoundStmt>(lambda->getBody());

    if (!algorithm::isEditable(*lambda, *result.SourceManager) || lambda->isGenericLambda() ||
        lambda->capture_size() != 0 || method->getNumParams() != (unary != nullptr ? 1U : 2U) || body == nullptr ||
        body->size() != 1)
    {
      return;
    }

    auto const* ret = dyn_cast<ReturnStmt>(body->body_front());

    if (ret == nullptr || ret->getRetValue() == nullptr)
    {
      return;
    }

    auto const* value = ret->getRetValue()->IgnoreParenImpCasts();

    // Deducing auto drops top-level const. On a class result that can change the next overload.
    if (!ASTContext::hasSameUnqualifiedType(value->getType(), method->getReturnType()) ||
        (value->getType()->isRecordType() && !ASTContext::hasSameType(value->getType(), method->getReturnType())))
    {
      return;
    }

    // A member pointer does not perform the lambda's implicit parameter conversions.
    auto const element = algorithm::rangeValueType(result.Nodes.getNodeAs<Expr>("range")->getType(), *result.Context);

    for (auto const* parameter : method->parameters())
    {
      if (auto const type = parameter->getType().getNonReferenceType();
          element.isNull() || type.isVolatileQualified() || !ASTContext::hasSameUnqualifiedType(element, type))
      {
        return;
      }
    }

    auto const* first = method->getParamDecl(0);
    auto const* call = result.Nodes.getNodeAs<CallExpr>("call");

    if (unary != nullptr)
    {
      auto const* called = projectedMethod(value, first);
      // Removing a noexcept wrapper must not let an exception escape instead of terminating.
      if (called != nullptr && method->getType()->castAs<FunctionProtoType>()->isNothrow(true) &&
          !called->getType()->castAs<FunctionProtoType>()->isNothrow())
      {
        return;
      }

      auto const* member = called != nullptr ? static_cast<ValueDecl const*>(called) : projectedField(value, first);

      if (member != nullptr)
      {
        auto const form = result.Nodes.getNodeAs<VarDecl>("transform") != nullptr ? ProjectionForm::Transform
                                                                                  : ProjectionForm::Predicate;
        _candidates.push_back({.call = call, .lambda = lambda, .member = member, .form = form});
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
      _candidates.push_back({.call = call, .lambda = lambda, .member = field, .form = ProjectionForm::Ordering});
    }
  }

  void UseRangesProjectionCheck::onEndOfTranslationUnit()
  {
    for (auto const& [call, lambda, member, form] : _candidates)
    {
      if (!acceptsProjection(*call, *lambda, *member, form))
      {
        continue;
      }

      if (form == ProjectionForm::Ordering)
      {
        diag(lambda->getBeginLoc(), "use std::ranges::less with a projection instead of a double-argument lambda");
      }
      else
      {
        diag(lambda->getBeginLoc(),
             "use a member pointer as the %select{predicate|transform operation}0 instead of a lambda")
          << (form == ProjectionForm::Transform ? 1 : 0);
      }
    }

    _candidates.clear();
  }
} // namespace clang::tidy::aobus
