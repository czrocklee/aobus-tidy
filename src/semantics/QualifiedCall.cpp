// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "QualifiedCall.h"

#include "Equivalence.h"
#include "SemaQuery.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclarationName.h>
#include <clang/AST/Expr.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <clang/Sema/DeclSpec.h>
#include <clang/Sema/Lookup.h>
#include <clang/Sema/Sema.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>

namespace clang::tidy::aobus
{
  namespace
  {
    Equivalence compareWithCallIn(DeclContext* space, CallExpr const& call, ASTContext const& context)
    {
      auto const* function = call.getDirectCallee();
      auto* sema = semaFor(context);

      if (space == nullptr || function == nullptr || sema == nullptr || isTypeDependentCall(call))
      {
        return Equivalence::Unknown;
      }

      auto query = SemaQuery{*sema, DynTypedNode::create(call)};
      auto optArguments = query.writtenArguments({call.getArgs(), call.getNumArgs()});

      if (!optArguments)
      {
        return Equivalence::Unknown;
      }

      auto found = LookupResult{*sema, function->getDeclName(), call.getExprLoc(), Sema::LookupOrdinaryName};
      sema->LookupQualifiedName(found, space);
      found.suppressDiagnostics();

      if (found.empty())
      {
        return Equivalence::Unknown;
      }

      auto callee = sema->BuildDeclarationNameExpr(CXXScopeSpec{}, found, false);

      if (callee.isUsable())
      {
        callee = sema->BuildCallExpr(nullptr, callee.get(), call.getBeginLoc(), *optArguments, call.getRParenLoc());
      }

      return callee.isUsable() && !query.hasFailed() && isEquivalent(call, *callee.get()) ? Equivalence::Same
                                                                                          : Equivalence::Different;
    }
  } // namespace

  bool isTypeDependentCall(CallExpr const& call)
  {
    return call.isTypeDependent() ||
           llvm::any_of(call.arguments(), [](Expr const* argument) { return argument->isTypeDependent(); });
  }

  Equivalence compareWithGlobalCall(CallExpr const& call, ASTContext const& context)
  {
    return compareWithCallIn(context.getTranslationUnitDecl(), call, context);
  }

  Equivalence compareWithStdCall(CallExpr const& call, ASTContext const& context)
  {
    auto const* sema = semaFor(context);
    return sema != nullptr ? compareWithCallIn(sema->getStdNamespace(), call, context) : Equivalence::Unknown;
  }
} // namespace clang::tidy::aobus
