// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "RangeAlgorithms.h"

#include "analysis/ClassFinder.h"
#include "analysis/Declarations.h"
#include "analysis/Equivalence.h"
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

    bool isLibraryOperator(ExprResult operation, CXXRecordDecl const& iterator)
    {
      if (!operation.isUsable())
      {
        return false;
      }

      Expr const* expr = operation.get();

      if (auto const* rewritten = dyn_cast<CXXRewrittenBinaryOperator>(expr); rewritten != nullptr)
      {
        expr = rewritten->getDecomposedForm().InnerBinOp;
      }

      auto const* call = dyn_cast<CXXOperatorCallExpr>(expr);
      auto const* callee = call != nullptr ? call->getDirectCallee() : nullptr;

      if (callee == nullptr || !iterator.getASTContext().getSourceManager().isInSystemHeader(callee->getLocation()))
      {
        return false;
      }

      // ADL can find an element's operator in a third-party system header, not in the iterator's library.
      auto const* space = iterator.getDeclContext()->getEnclosingNamespaceContext();
      return isFromStd(*callee) || callee->getDeclContext()->getEnclosingNamespaceContext()->Equals(space);
    }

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

  Equivalence compareWithRangeEnd(CallExpr const& end, Expr const& range, ASTContext const& context)
  {
    auto* sema = semaFor(context);

    if (sema == nullptr || range.isTypeDependent())
    {
      return Equivalence::Unknown;
    }

    auto query = SemaQuery{*sema, DynTypedNode::create(end)};
    auto* accessor = rangesObject(*sema, query, "end");
    auto* argument = query.writtenArgument(range);

    if (accessor == nullptr || argument == nullptr)
    {
      return Equivalence::Unknown;
    }

    auto const location = end.getExprLoc();
    auto const used = sema->BuildCallExpr(nullptr, accessor, location, argument, location);
    auto const* usedEnd =
      used.isUsable() ? resolveEnd(dyn_cast<CallExpr>(used.get()->IgnoreImplicit()), *sema) : nullptr;
    auto const* writtenEnd = resolveEnd(&end, *sema);

    if (usedEnd == nullptr || writtenEnd == nullptr || query.hasFailed())
    {
      return Equivalence::Unknown;
    }

    return declaresSameEntity(usedEnd->getDirectCallee(), writtenEnd->getDirectCallee()) &&
               !isDispatchSuppressed(*writtenEnd)
             ? Equivalence::Same
             : Equivalence::Different;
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
    auto* iterator = query.valueOf(context.getLValueReferenceType(type));
    auto const read = sema->BuildUnaryOp(nullptr, location, UO_Deref, iterator);

    // In the supported standard containers, begin and end have the same iterator type.
    if (!isLibraryOperator(read, *iteratorClass) ||
        !isLibraryOperator(sema->BuildUnaryOp(nullptr, location, UO_PreInc, iterator), *iteratorClass) ||
        !isLibraryOperator(sema->BuildBinOp(nullptr, location, BO_NE, iterator, iterator), *iteratorClass) ||
        !isLibraryOperator(sema->BuildBinOp(nullptr, location, BO_EQ, iterator, iterator), *iteratorClass))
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
