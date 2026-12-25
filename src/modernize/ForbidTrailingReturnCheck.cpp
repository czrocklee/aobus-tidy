// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ForbidTrailingReturnCheck.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/STLExtras.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    struct ReturnTypeVisitor : public RecursiveASTVisitor<ReturnTypeVisitor>
    {
      FunctionDecl const& function;
      bool usesFunctionScope = false;
      bool namesClassMember = false;

      explicit ReturnTypeVisitor(FunctionDecl const& declaration)
        : function{declaration}
      {
      }

      // Nested lambdas and function types have parameters of their own.
      bool isParameter(ValueDecl const* declaration) const
      {
        auto const* parameter = dyn_cast<ParmVarDecl>(declaration);
        return parameter != nullptr && llvm::is_contained(function.parameters(), parameter);
      }

      // The enumerators of an unscoped enumeration are members of the class too.
      static bool isClassMember(NamedDecl const& declaration)
      {
        return declaration.getDeclContext()->getRedeclContext()->isRecord();
      }

      bool VisitDeclRefExpr(DeclRefExpr* reference)
      {
        usesFunctionScope |= isParameter(reference->getDecl());
        namesClassMember |= !reference->hasQualifier() && isClassMember(*reference->getDecl());
        return true;
      }

      bool VisitOverloadExpr(OverloadExpr* overloads)
      {
        // A template does not select one of the functions yet, but calling a member function needs this.
        usesFunctionScope |= llvm::any_of(
          overloads->decls(),
          [](NamedDecl const* declaration)
          {
            auto const* method = dyn_cast_or_null<CXXMethodDecl>(declaration->getUnderlyingDecl()->getAsFunction());
            return method != nullptr && !method->isStatic();
          });
        namesClassMember |=
          overloads->getQualifier().getKind() == NestedNameSpecifier::Kind::Null &&
          llvm::any_of(overloads->decls(), [](NamedDecl const* declaration) { return isClassMember(*declaration); });
        return true;
      }

      bool VisitSizeOfPackExpr(SizeOfPackExpr* pack)
      {
        usesFunctionScope |= isa<ValueDecl>(pack->getPack()) && isParameter(cast<ValueDecl>(pack->getPack()));
        return true;
      }

      bool VisitCXXThisExpr(CXXThisExpr* /*expr*/)
      {
        usesFunctionScope = true;
        return true;
      }

      bool VisitTypeLoc(TypeLoc loc)
      {
        auto const* type = loc.getTypePtr();
        NamedDecl const* declaration = nullptr;

        // The visitor also reaches the types in the qualifier.
        if (loc.getPrefix())
        {
          return true;
        }

        if (auto const* alias = dyn_cast<TypedefType>(type); alias != nullptr)
        {
          declaration = alias->getDecl();
        }
        else if (auto const* imported = dyn_cast<UsingType>(type); imported != nullptr)
        {
          declaration = imported->getDecl();
        }
        else if (auto const* unresolved = dyn_cast<UnresolvedUsingType>(type); unresolved != nullptr)
        {
          declaration = unresolved->getDecl();
        }
        else if (auto const* tag = dyn_cast<TagType>(type); tag != nullptr)
        {
          declaration = tag->getDecl();
        }
        else if (auto const* specialization = dyn_cast<TemplateSpecializationType>(type); specialization != nullptr)
        {
          declaration = specialization->getTemplateName().getAsTemplateDecl();
        }

        // A class template's own name needs its arguments outside the class.
        namesClassMember |= isa<InjectedClassNameType>(type) || (declaration != nullptr && isClassMember(*declaration));
        return true;
      }
    };
  } // namespace

  void ForbidTrailingReturnCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(
      functionDecl(hasTrailingReturn(), unless(isImplicit()), unless(isInstantiated())).bind("func"), this);
  }

  void ForbidTrailingReturnCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const* func = result.Nodes.getNodeAs<FunctionDecl>("func");

    if (func == nullptr)
    {
      return;
    }

    SourceLocation const loc = func->getLocation();

    if (loc.isInvalid() || loc.isMacroID() || sm.isInSystemHeader(loc))
    {
      return;
    }

    // Lambdas and deduction guides have no leading return-type syntax.
    if (func->isCXXClassMember())
    {
      if (auto const* rd = dyn_cast<CXXRecordDecl>(func->getDeclContext()); rd != nullptr && rd->isLambda())
      {
        return;
      }
    }

    if (isa<CXXDeductionGuideDecl>(func))
    {
      return;
    }

    auto visitor = ReturnTypeVisitor{*func};

    if (auto const functionLoc = func->getFunctionTypeLoc(); !functionLoc.isNull())
    {
      visitor.TraverseTypeLoc(functionLoc.getReturnLoc());
    }

    // Moving the written type before the parameter list loses access to parameters and this.
    if (visitor.usesFunctionScope)
    {
      return;
    }

    diag(loc,
         "non-lambda function %0 uses trailing return type; "
         "use traditional return type syntax%select{| and qualify the names of class members}1")
      << func << (func->isOutOfLine() && func->isCXXClassMember() && visitor.namesClassMember);
  }
} // namespace clang::tidy::aobus
