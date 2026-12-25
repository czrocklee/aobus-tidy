// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseRangesProjectionCheck.h"

#include "AlgorithmHelpers.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Attr.h>
#include <clang/AST/CXXInheritance.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/IdentifierTable.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/OperatorKinds.h>
#include <clang/Basic/Specifiers.h>
#include <llvm/ADT/STLExtras.h>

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
    auto const output = expr().bind("output");
    auto const array = hasType(hasUnqualifiedDesugaredType(arrayType()));
    auto const range = expr(anyOf(array, algorithm::multipassRange())).bind("range");
    // With default arguments hidden, a written projection adds an argument and rules out the call.
    auto const unary = lambdaExpr().bind("unary");
    auto const call = cxxOperatorCallExpr(
      hasOverloadedOperatorName("()"),
      hasArgument(1, range),
      anyOf(
        allOf(argumentCountIs(3), hasArgument(0, declRefExpr(to(predicate))), hasArgument(2, unary)),
        allOf(argumentCountIs(4),
              hasArgument(0, declRefExpr(to(transform))),
              hasArgument(2, output),
              hasArgument(3, unary)),
        allOf(
          argumentCountIs(3), hasArgument(0, declRefExpr(to(ordering))), hasArgument(2, lambdaExpr().bind("binary")))));
    finder->addMatcher(traverse(TK_IgnoreUnlessSpelledInSource, call), this);
  }

  namespace
  {
    QualType elementType(QualType range, ASTContext const& context)
    {
      if (auto const* array = context.getAsArrayType(range); array != nullptr)
      {
        return array->getElementType();
      }

      // Only trust value_type on the matched standard containers, not arbitrary proxy ranges.
      auto const* record = range->getAsCXXRecordDecl();
      auto const* value = record->lookup(&context.Idents.get("value_type")).find_first<TypedefNameDecl>();
      return value != nullptr ? value->getUnderlyingType() : QualType{};
    }

    // The type that `*output = value` assigns to, or null if it is unknown.
    QualType assignedType(Expr const& output, ASTContext const& context)
    {
      auto const type = output.getType().getNonReferenceType();

      if (type->isArrayType() || type->isPointerType())
      {
        return QualType{type->getPointeeOrArrayElementType(), 0};
      }

      auto const* iterator = type->getAsCXXRecordDecl();
      auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(iterator);

      // An insert iterator keeps the container and an ostream_iterator the value as its first argument.
      if (specialization != nullptr && specialization->isInStdNamespace() &&
          specialization->getTemplateArgs().size() > 0 &&
          specialization->getTemplateArgs()[0].getKind() == TemplateArgument::Type)
      {
        auto const argument = specialization->getTemplateArgs()[0].getAsType();
        auto const* container = argument->getAsCXXRecordDecl();
        auto const name = specialization->getName();

        if (name == "ostream_iterator")
        {
          return argument;
        }

        if (name.ends_with("insert_iterator") && container != nullptr && container->isInStdNamespace())
        {
          return elementType(argument, context);
        }
      }

      if (iterator != nullptr && iterator->hasDefinition())
      {
        for (auto const* found : iterator->lookup(context.DeclarationNames.getCXXOperatorName(OO_Star)))
        {
          if (auto const* method = dyn_cast<CXXMethodDecl>(found);
              method != nullptr && method->param_empty() && method->getReturnType()->isLValueReferenceType())
          {
            return method->getReturnType().getNonReferenceType();
          }
        }
      }

      return {};
    }

    // The lambda returns a copy, but a projection returns a reference to the member.
    // A class can have another assignment operator for it. A predicate only converts the result to bool.
    bool canTakeReference(Expr const* output, ASTContext const& context)
    {
      auto const target = output != nullptr ? assignedType(*output, context) : context.BoolTy;
      return !target.isNull() && target->isScalarType();
    }

    bool isParameterReference(Expr const* object, ParmVarDecl const* parameter)
    {
      auto const* ref = dyn_cast<DeclRefExpr>(object->IgnoreParenImpCasts());
      return ref != nullptr && ref->getDecl() == parameter && parameter->getType()->isLValueReferenceType() &&
             parameter->getType().getNonReferenceType().isConstQualified();
    }

    // The algorithm applies the member pointer to the element, without the lambda's access rights or qualifiers.
    bool isReachable(CXXRecordDecl const* element, CXXRecordDecl const* owner)
    {
      if (element == nullptr || owner == nullptr || declaresSameEntity(element, owner))
      {
        return element != nullptr && owner != nullptr;
      }

      auto paths = CXXBasePaths{};
      return element->isDerivedFrom(owner, paths) &&
             !paths.isAmbiguous(owner->getASTContext().getCanonicalTagType(owner)) &&
             llvm::any_of(paths, [](CXXBasePath const& path) { return path.Access == AS_public; });
    }

    CXXRecordDecl const* elementRecord(ParmVarDecl const& parameter)
    {
      return parameter.getType().getNonReferenceType()->getAsCXXRecordDecl();
    }

    // A projection returns a reference, which a packed field might not be aligned for.
    bool isPacked(FieldDecl const& field)
    {
      auto const* record = field.getParent();
      return field.hasAttr<PackedAttr>() || record->hasAttr<PackedAttr>() || record->hasAttr<MaxFieldAlignmentAttr>();
    }

    FieldDecl const* projectedField(Expr const* expr, ParmVarDecl const* parameter)
    {
      auto const* member = dyn_cast<MemberExpr>(expr->IgnoreParenImpCasts());

      if (member == nullptr || member->isArrow() || !isParameterReference(member->getBase(), parameter))
      {
        return nullptr;
      }

      auto const* field = dyn_cast<FieldDecl>(member->getMemberDecl());
      return field != nullptr && !field->isBitField() && !field->getType()->isReferenceType() && !isPacked(*field) &&
                 isReachable(elementRecord(*parameter), dyn_cast<CXXRecordDecl>(field->getParent()))
               ? field
               : nullptr;
    }

    // [namespace.std] does not generally permit taking the address of a library member function.
    bool isStandardLibraryMethod(CXXMethodDecl const& method)
    {
      for (auto const* context = method.getDeclContext(); context != nullptr; context = context->getParent())
      {
        if (context->isStdNamespace())
        {
          return true;
        }
      }

      return false;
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

      if (method == nullptr || !method->isConst() || method->getIdentifier() == nullptr ||
          method->isFunctionTemplateSpecialization() || method->isImmediateFunction() ||
          isStandardLibraryMethod(*method) || !isReachable(elementRecord(*parameter), method->getParent()))
      {
        return false;
      }

      auto const* member = dyn_cast<MemberExpr>(call->getCallee()->IgnoreParenImpCasts());
      // An explicit qualifier suppresses virtual dispatch; a member pointer does not.
      return member != nullptr && !(method->isVirtual() && member->hasQualifier()) &&
             member->getFoundDecl().getDecl()->getDeclContext()->lookup(method->getDeclName()).isSingleResult();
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

    if (!ASTContext::hasSameUnqualifiedType(value->getType(), method->getReturnType()))
    {
      return;
    }

    // A member pointer does not perform the lambda's implicit parameter conversions.
    auto const element = elementType(result.Nodes.getNodeAs<Expr>("range")->getType(), *result.Context);

    for (auto const* parameter : method->parameters())
    {
      if (element.isNull() || !ASTContext::hasSameUnqualifiedType(element, parameter->getType().getNonReferenceType()))
      {
        return;
      }
    }

    auto const* first = method->getParamDecl(0);

    if (unary != nullptr)
    {
      if (bool const isMethod = isMethodProjection(value, first);
          (isMethod && !cast<CXXMemberCallExpr>(value)->getMethodDecl()->getReturnType()->isReferenceType()) ||
          ((isMethod || projectedField(value, first) != nullptr) &&
           canTakeReference(result.Nodes.getNodeAs<Expr>("output"), *result.Context)))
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
