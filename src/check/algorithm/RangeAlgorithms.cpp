// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "RangeAlgorithms.h"

#include "analysis/ClassFinder.h"
#include "analysis/Declarations.h"
#include "analysis/QualifiedNames.h"
#include "analysis/SemaQuery.h"
#include "analysis/ValueTypes.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <clang/Sema/Lookup.h>
#include <clang/Sema/Ownership.h>
#include <clang/Sema/Sema.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLExtras.h>

#include <cstdint>
#include <optional>

namespace clang::tidy::aobus
{
  namespace
  {
    // std::ranges::end names a function object, but std::ranges::less is a class to instantiate.
    Expr* rangesObject(Sema& sema, SemaQuery const& query, StringRef name)
    {
      auto* ranges = query.lookupQualified(sema.getStdNamespace(), "ranges").getAsSingle<NamespaceDecl>();
      auto* declaration = query.lookupQualified(ranges, name).getAsSingle<NamedDecl>();

      if (auto* object = dyn_cast_or_null<VarDecl>(declaration); object != nullptr)
      {
        return sema.BuildDeclRefExpr(object, object->getType().getNonReferenceType(), VK_LValue, SourceLocation{});
      }

      auto const* record = dyn_cast_or_null<CXXRecordDecl>(declaration);
      return record != nullptr ? query.valueOf(sema.Context.getCanonicalTagType(record)) : nullptr;
    }

    CXXOperatorCallExpr const* operatorCall(Expr const& expression)
    {
      auto const* rewritten = dyn_cast<CXXRewrittenBinaryOperator>(&expression);
      auto const* inner = rewritten != nullptr ? rewritten->getDecomposedForm().InnerBinOp : &expression;
      return dyn_cast<CXXOperatorCallExpr>(inner);
    }

    bool isLibraryFunction(FunctionDecl const* callee, CXXRecordDecl const& iterator)
    {
      if (callee == nullptr || !iterator.getASTContext().getSourceManager().isInSystemHeader(callee->getLocation()))
      {
        return false;
      }

      // ADL can find an element's operator in a third-party system header, not in the iterator's library.
      auto const* space = iterator.getDeclContext()->getEnclosingNamespaceContext();
      return isFromStd(*callee) || callee->getDeclContext()->getEnclosingNamespaceContext()->Equals(space);
    }

    bool isLibraryOperator(ExprResult operation, CXXRecordDecl const& iterator)
    {
      auto const* call = operation.isUsable() ? operatorCall(*operation.get()) : nullptr;
      return call != nullptr && isLibraryFunction(call->getDirectCallee(), iterator);
    }

    // IgnoreImplicit leaves the calls that implement conversion operators and converting constructors.
    FunctionDecl const* implicitConversion(Expr const& argument)
    {
      auto const* value = argument.IgnoreImplicit();

      while (auto const* init = dyn_cast<CXXConstructExpr>(value))
      {
        auto const* ctor = init->getConstructor();

        if (!ctor->isCopyOrMoveConstructor() || !ctor->isTrivial())
        {
          return ctor;
        }

        // A by-value parameter can copy the reference returned by a conversion operator.
        value = init->getArg(0)->IgnoreImplicit();
      }

      auto const* call = dyn_cast<CXXMemberCallExpr>(value);
      return call != nullptr ? dyn_cast_or_null<CXXConversionDecl>(call->getMethodDecl()) : nullptr;
    }

    bool isSameComparison(CXXOperatorCallExpr const* first, CXXOperatorCallExpr const* second)
    {
      if (first == nullptr || second == nullptr || first->isReversed() != second->isReversed() ||
          !declaresSameEntity(first->getDirectCallee(), second->getDirectCallee()))
      {
        return false;
      }

      for (std::uint32_t i = 0; i < 2; ++i)
      {
        auto const* before = implicitConversion(*first->getArg(i));
        auto const* after = implicitConversion(*second->getArg(i));

        if (before == nullptr && after == nullptr)
        {
          continue;
        }

        // A list iterator can convert to const_iterator. A library wrapper alone is not enough:
        // optional<T> can forward a temporary sentinel to a different constructor of T.
        auto const* ctor = dyn_cast_or_null<CXXConstructorDecl>(before);

        if (ctor == nullptr || !declaresSameEntity(ctor, after) ||
            !ctor->getASTContext().getSourceManager().isInSystemHeader(ctor->getLocation()) ||
            !isLibraryFunction(first->getDirectCallee(), *ctor->getParent()))
        {
          return false;
        }
      }

      return true;
    }

    struct IteratorComparisons final
    {
      Sema& sema;
      SemaQuery const& query;
      SourceLocation location;

      CXXOperatorCallExpr const* resolve(BinaryOperatorKind op, QualType left, QualType right) const
      {
        auto const result = sema.BuildBinOp(nullptr, location, op, query.valueOf(left), query.valueOf(right));
        return result.isUsable() && !query.hasFailed() ? operatorCall(*result.get()) : nullptr;
      }

      // libstdc++ names the sentinel, libc++ compares two temporaries, and MSVC stores the iterator as const.
      bool isStableForContains(CXXOperatorCallExpr const* named, QualType iterator, QualType sentinel) const
      {
        // Returning a proxy as bool can call a different conversion than testing it in the search loop.
        if (named == nullptr || !named->isPRValue() || !named->getType()->isBooleanType())
        {
          return false;
        }

        auto const last = sema.Context.getLValueReferenceType(sentinel);
        auto const storedIterator = sema.Context.getLValueReferenceType(iterator.withConst());
        return isSameComparison(named, resolve(BO_NE, iterator, last)) &&
               isSameComparison(named, resolve(BO_NE, iterator, sentinel)) &&
               isSameComparison(named, resolve(BO_NE, storedIterator, sentinel));
      }
    };

    // A custom allocator can distinguish copying a scalar from moving it via its construct overloads.
    bool isScalarInserter(QualType type, SemaQuery const& query)
    {
      auto const [iterator, arguments] = getSpecialization(type.getCanonicalType());
      auto const argument = typeArgumentAt(arguments, 0);

      if (iterator == nullptr || !iterator->isInStdNamespace() || argument.isNull())
      {
        return false;
      }

      if (iterator->getName() == "ostream_iterator")
      {
        return argument->isScalarType();
      }

      auto* container = argument->getAsCXXRecordDecl();

      if (!iterator->getName().ends_with("insert_iterator") || container == nullptr || !container->isInStdNamespace())
      {
        return false;
      }

      auto const* value = query.lookupQualified(container, "value_type").getAsSingle<TypedefNameDecl>();
      auto const* allocator = query.lookupQualified(container, "allocator_type").getAsSingle<TypedefNameDecl>();
      auto const* record = allocator != nullptr ? allocator->getUnderlyingType()->getAsCXXRecordDecl() : nullptr;
      return value != nullptr && value->getUnderlyingType()->isScalarType() && record != nullptr &&
             hasQualifiedName(*record, "std::allocator");
    }

    // A field or a reference-returning method passes a reference where the lambda returned a copy.
    // Resolve *out on the algorithm's lvalue, including non-member operators found by ADL.
    bool acceptsReference(Expr const& output, Sema& sema, SemaQuery const& query)
    {
      auto* iterator = query.valueOf(sema.Context.getLValueReferenceType(output.getType()));
      auto const target = sema.BuildUnaryOp(nullptr, output.getExprLoc(), UO_Deref, iterator);

      if (!target.isUsable() || !target.get()->isLValue())
      {
        return false;
      }

      auto const type = target.get()->getType();
      return type->isScalarType() || isScalarInserter(type, query);
    }

    // The call of a function named end() in the body of a function that only forwards to it.
    CallExpr const* findEndCall(Stmt const* statement)
    {
      if (auto const* call = dyn_cast_or_null<CallExpr>(statement); call != nullptr)
      {
        if (auto const* function = call->getDirectCallee();
            function != nullptr && function->getIdentifier() != nullptr && function->getName() == "end")
        {
          return call;
        }
      }

      if (statement != nullptr)
      {
        for (auto const* child : statement->children())
        {
          if (auto const* call = findEndCall(child); call != nullptr)
          {
            return call;
          }
        }
      }

      return nullptr;
    }

    // The call of the range's own end(), which functions such as std::end() forward to.
    CallExpr const* resolveEnd(CallExpr const* call, Sema& sema)
    {
      while (call != nullptr && !isa<CXXMemberCallExpr>(call))
      {
        auto const* function = call->getDirectCallee();

        if (function == nullptr || !isFromStd(*function))
        {
          break;
        }

        if (function->isTemplateInstantiation() && !function->isDefined())
        {
          // Sema completes the declaration.
          // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
          sema.InstantiateFunctionDefinition(call->getExprLoc(), const_cast<FunctionDecl*>(function));
        }

        call = findEndCall(function->getBody());
      }

      return call != nullptr && call->getDirectCallee() != nullptr ? call : nullptr;
    }

    // Whether the source names the class whose virtual function it calls, as in `range.Base::end()`.
    bool isDispatchSuppressed(CallExpr const& call)
    {
      auto const* member = dyn_cast<MemberExpr>(call.getCallee()->IgnoreParens());
      auto const* method = dyn_cast_or_null<CXXMethodDecl>(call.getDirectCallee());
      return member != nullptr && member->hasQualifier() && method != nullptr && method->isVirtual();
    }
  } // namespace

  bool hasStableSearchComparison(Expr const& comparison, CallExpr const& end, QualType sentinel, bool contains)
  {
    // A built-in comparison can still invoke a sentinel's conversion to a pointer.
    if (auto const* binary = dyn_cast<BinaryOperator>(&comparison); binary != nullptr)
    {
      return binary->getLHS()->IgnoreUnlessSpelledInSource()->getType()->isPointerType() &&
             binary->getRHS()->IgnoreUnlessSpelledInSource()->getType()->isPointerType();
    }

    // ranges::end returns a value. Copying a polymorphic sentinel through a base reference can slice it.
    if (auto const* record = end.getType()->getAsCXXRecordDecl();
        end.isGLValue() && record != nullptr && (!record->hasDefinition() || record->isPolymorphic()))
    {
      return false;
    }

    auto const* call = operatorCall(comparison);
    auto const* callee = call != nullptr ? call->getDirectCallee() : nullptr;

    if (callee == nullptr || comparison.isTypeDependent())
    {
      return false;
    }

    auto const& context = callee->getASTContext();
    auto* sema = semaFor(context);

    if (sema == nullptr)
    {
      return false;
    }

    auto const* rewritten = dyn_cast<CXXRewrittenBinaryOperator>(&comparison);
    auto const opcode =
      rewritten != nullptr ? rewritten->getOpcode() : BinaryOperator::getOverloadedOpcode(call->getOperator());
    auto const* left = (rewritten != nullptr ? rewritten->getLHS() : call->getArg(0))->IgnoreUnlessSpelledInSource();
    auto const* right = (rewritten != nullptr ? rewritten->getRHS() : call->getArg(1))->IgnoreUnlessSpelledInSource();
    auto const lhs = left->getType().getUnqualifiedType();
    auto const rhs = right->getType().getUnqualifiedType();
    auto const query = SemaQuery{*sema, DynTypedNode::create(comparison)};
    auto const comparisons = IteratorComparisons{.sema = *sema, .query = query, .location = comparison.getExprLoc()};
    auto const* named =
      comparisons.resolve(opcode, context.getLValueReferenceType(lhs), context.getLValueReferenceType(rhs));

    if (!isSameComparison(call, named))
    {
      return false;
    }

    auto const iterator = left == &end ? rhs : lhs;

    // Both cend() and std::end<const V>(v) can select a mixed comparison via ADL.
    // A range with a distinct sentinel, however, can use that same sentinel in the algorithm.
    if (!ASTContext::hasSameUnqualifiedType(end.getType(), sentinel))
    {
      if (auto const* record = iterator->getAsCXXRecordDecl(); record == nullptr || !isLibraryFunction(callee, *record))
      {
        return false;
      }
    }

    if (!contains)
    {
      return true;
    }

    // Even for end() == find(...), contains compares find(...) != last.
    if (opcode != BO_NE || !ASTContext::hasSameType(lhs, iterator) || !ASTContext::hasSameType(rhs, sentinel))
    {
      named =
        comparisons.resolve(BO_NE, context.getLValueReferenceType(iterator), context.getLValueReferenceType(sentinel));
    }

    return comparisons.isStableForContains(named, iterator, sentinel);
  }

  QualType searchEndType(CallExpr const& end, Expr const& range, ASTContext const& context)
  {
    if (range.getType()->isArrayType())
    {
      return context.getArrayDecayedType(range.getType());
    }

    auto* sema = semaFor(context);

    if (sema == nullptr || range.isTypeDependent())
    {
      return {};
    }

    auto query = SemaQuery{*sema, DynTypedNode::create(end)};
    auto* accessor = rangesObject(*sema, query, "end");
    auto* argument = query.writtenArgument(range);

    if (accessor == nullptr || argument == nullptr)
    {
      return {};
    }

    auto const location = end.getExprLoc();
    auto const used = sema->BuildCallExpr(nullptr, accessor, location, argument, location);

    if (!used.isUsable() || query.hasFailed())
    {
      return {};
    }

    // Standard containers guarantee the same position even for cend(). Custom ranges need proof.
    if (auto const* record = range.getType()->getAsCXXRecordDecl(); record != nullptr && !record->isInStdNamespace())
    {
      auto const* usedEnd = resolveEnd(dyn_cast<CallExpr>(used.get()->IgnoreImplicit()), *sema);

      if (auto const* writtenEnd = resolveEnd(&end, *sema);
          usedEnd == nullptr || writtenEnd == nullptr || query.hasFailed() || isDispatchSuppressed(*writtenEnd) ||
          !declaresSameEntity(usedEnd->getDirectCallee(), writtenEnd->getDirectCallee()))
      {
        return {};
      }
    }

    return used.get()->getType().getUnqualifiedType();
  }

  QualType countElementType(Expr const& range, ASTContext const& context)
  {
    if (auto const* array = context.getAsArrayType(range.getType()); array != nullptr)
    {
      return array->getElementType();
    }

    auto* sema = semaFor(context);

    if (sema == nullptr || range.isTypeDependent())
    {
      return {};
    }

    auto const query = SemaQuery{*sema, DynTypedNode::create(range)};
    auto* record = range.getType()->getAsCXXRecordDecl();

    // A library iterator can return int& by dereferencing a user-defined allocator pointer.
    for (auto const* name : {"pointer", "const_pointer"})
    {
      auto const* alias = query.lookupQualified(record, name).getAsSingle<TypedefNameDecl>();

      if (alias != nullptr && !alias->getUnderlyingType()->isPointerType())
      {
        return {};
      }
    }

    auto* begin = rangesObject(*sema, query, "begin");
    auto* object = query.valueOf(context.getLValueReferenceType(range.getType()));
    auto const location = range.getExprLoc();
    auto const first = begin != nullptr ? sema->BuildCallExpr(nullptr, begin, location, object, location) : ExprError();

    if (!first.isUsable() || query.hasFailed())
    {
      return {};
    }

    auto const type = first.get()->getType();

    if (type->isPointerType())
    {
      return type->getPointeeType();
    }

    auto const* iteratorClass = type->getAsCXXRecordDecl();

    if (iteratorClass == nullptr)
    {
      return {};
    }

    // Algorithms dereference a named iterator. Its result need not be the container's value_type.
    auto const reference = context.getLValueReferenceType(type);
    auto* iterator = query.valueOf(reference);
    auto const read = sema->BuildUnaryOp(nullptr, location, UO_Deref, iterator);

    // In the supported standard containers, begin and end have the same iterator type.
    auto const comparisons = IteratorComparisons{.sema = *sema, .query = query, .location = location};
    auto const* named = comparisons.resolve(BO_NE, reference, reference);

    if (!isLibraryOperator(read, *iteratorClass) ||
        !isLibraryOperator(sema->BuildUnaryOp(nullptr, location, UO_PreInc, iterator), *iteratorClass) ||
        !isLibraryOperator(sema->BuildBinOp(nullptr, location, BO_EQ, iterator, iterator), *iteratorClass) ||
        named == nullptr || !isLibraryFunction(named->getDirectCallee(), *iteratorClass) ||
        !comparisons.isStableForContains(named, type, type))
    {
      return {};
    }

    return query.hasFailed() ? QualType{} : read.get()->getType();
  }

  bool acceptsExtremum(Expr const& range, ArrayRef<Expr const*> callables, StringRef name, ASTContext const& context)
  {
    auto* sema = semaFor(context);

    if (sema == nullptr)
    {
      return false;
    }

    auto query = SemaQuery{*sema, DynTypedNode::create(range)};
    auto* algorithm = rangesObject(*sema, query, name);
    auto* argument = query.writtenArgument(range);
    auto optArguments = query.writtenArguments(callables);

    if (algorithm == nullptr || argument == nullptr || !optArguments)
    {
      return false;
    }

    optArguments->insert(optArguments->begin(), argument);
    auto const location = range.getExprLoc();
    return sema->BuildCallExpr(nullptr, algorithm, location, *optArguments, location).isUsable() && !query.hasFailed();
  }

  bool acceptsProjection(CallExpr const& call, LambdaExpr const& lambda, ValueDecl const& member, ProjectionForm form)
  {
    auto const& context = member.getASTContext();
    auto* sema = semaFor(context);
    auto const* record = dyn_cast<CXXRecordDecl>(member.getDeclContext());

    if (sema == nullptr || record == nullptr)
    {
      return false;
    }

    auto query = SemaQuery{*sema, DynTypedNode::create(call)};

    // A derived class must use &Derived::member for protected access. That name can hide the selected base member.
    if (member.getAccess() == AS_protected)
    {
      auto* element = lambda.getCallOperator()->getParamDecl(0)->getType().getNonReferenceType()->getAsCXXRecordDecl();
      auto const found = query.lookupQualified(element, member.getDeclName(), lambda.getBeginLoc());

      if (!found.isSingleResult() || !declaresSameEntity(found.getFoundDecl(), &member))
      {
        return false;
      }
    }

    auto const given = ArrayRef{call.getArgs(), call.getNumArgs()}.take_until(
      [&lambda](Expr const* argument) { return argument->IgnoreUnlessSpelledInSource() == &lambda; });
    auto optArguments = query.writtenArguments(given);

    if (!optArguments || optArguments->empty())
    {
      return false;
    }

    if (form == ProjectionForm::Ordering)
    {
      optArguments->push_back(rangesObject(*sema, query, "less"));
    }
    else if (form == ProjectionForm::Transform)
    {
      if (auto const* method = dyn_cast<CXXMethodDecl>(&member);
          (method == nullptr || method->getReturnType()->isReferenceType()) &&
          !acceptsReference(*given.back(), *sema, query))
      {
        return false;
      }
    }

    optArguments->push_back(query.valueOf(context.getMemberPointerType(member.getType(), std::nullopt, record)));

    // The first argument of the call is the algorithm, a function object.
    auto const location = call.getExprLoc();
    return !llvm::is_contained(*optArguments, nullptr) &&
           sema
             ->BuildCallExpr(
               nullptr, optArguments->front(), location, MutableArrayRef{*optArguments}.drop_front(), location)
             .isUsable() &&
           !query.hasFailed();
  }
} // namespace clang::tidy::aobus
