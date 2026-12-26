// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "QualifiedCall.h"

#include "LookupScope.h"
#include "analysis/Equivalence.h"
#include "analysis/SemaQuery.h"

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
#include <clang/Sema/Scope.h>
#include <clang/Sema/Sema.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>

namespace clang::tidy::aobus
{
  namespace
  {
    bool isStdHidden(CallExpr const& call, Sema& sema)
    {
      auto scope = LookupScope{sema, sema.CurContext, call};
      auto const name = DeclarationName{&sema.Context.Idents.get("std")};
      auto const hidesStd = [name](Decl const* decl)
      {
        auto const* space = dyn_cast<NamespaceBaseDecl>(decl);
        return cast<NamedDecl>(decl)->getDeclName() == name &&
               (space == nullptr || !space->getNamespace()->isStdNamespace());
      };

      auto found = LookupResult{sema, name, call.getExprLoc(), Sema::LookupNestedNameSpecifierName};
      found.suppressDiagnostics();
      sema.LookupName(found, scope.get());
      return found.isAmbiguous() || llvm::any_of(found, hidesStd) || llvm::any_of(scope.get()->decls(), hidesStd);
    }

    Equivalence compareWithCallIn(DeclContext* space, CallExpr const& call, ASTContext const& context)
    {
      auto const* function = call.getDirectCallee();
      auto* sema = semaFor(context);

      if (sema == nullptr)
      {
        return Equivalence::Unknown;
      }

      auto query = SemaQuery{*sema, DynTypedNode::create(call)};

      // Even the missing-header and dependent-call fallback would spell std:: rather than ::std::.
      if ((space == nullptr || space->isStdNamespace()) && isStdHidden(call, *sema))
      {
        return Equivalence::Different;
      }

      if (space == nullptr || function == nullptr || isTypeDependentCall(call))
      {
        return Equivalence::Unknown;
      }

      auto optArguments = query.writtenArguments({call.getArgs(), call.getNumArgs()});

      if (!optArguments)
      {
        return Equivalence::Unknown;
      }

      auto found = query.lookupQualified(space, function->getDeclName(), call.getExprLoc());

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
