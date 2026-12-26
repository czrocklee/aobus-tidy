// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "RangeAlgorithms.h"

#include "analysis/Declarations.h"
#include "analysis/Equivalence.h"
#include "analysis/SemaQuery.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Stmt.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/Specifiers.h>
#include <clang/Sema/Lookup.h>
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

  bool acceptsProjection(CallExpr const& call, Expr const& lambda, ValueDecl const& member, ProjectionForm form)
  {
    auto const& context = member.getASTContext();
    auto* sema = semaFor(context);
    auto const* record = dyn_cast<CXXRecordDecl>(member.getDeclContext());

    if (sema == nullptr || record == nullptr)
    {
      return false;
    }

    auto query = SemaQuery{*sema, DynTypedNode::create(call)};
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
