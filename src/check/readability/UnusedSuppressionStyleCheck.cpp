// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UnusedSuppressionStyleCheck.h"

#include "analysis/SourceLocations.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Attrs.inc>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/StmtCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4100)
#endif
    AST_MATCHER(Stmt, isStatementParent)
    {
      return isa<IfStmt,
                 ForStmt,
                 CXXForRangeStmt,
                 WhileStmt,
                 DoStmt,
                 SwitchStmt,
                 SwitchCase,
                 LabelStmt,
                 AttributedStmt>(Node);
    }
#ifdef _MSC_VER
#pragma warning(pop)
#endif

    bool isMarkedUnused(ValueDecl const& decl)
    {
      auto const* binding = dyn_cast<BindingDecl>(&decl);
      return decl.hasAttr<UnusedAttr>() || (binding != nullptr && binding->getDecomposedDecl()->hasAttr<UnusedAttr>());
    }

    ValueDecl const* getSuppressedVar(Expr const& operand)
    {
      auto const* ref = dyn_cast<DeclRefExpr>(operand.IgnoreParenImpCasts());
      return ref != nullptr && isa<VarDecl, BindingDecl>(ref->getDecl()) ? ref->getDecl() : nullptr;
    }

    // Naming a variable from elsewhere can have an effect that an attribute on its declaration lacks:
    // a lambda captures it, and a thread_local variable is initialized.
    bool isDeclaredIn(FunctionDecl const* function, ValueDecl const& decl)
    {
      auto const* var = dyn_cast<VarDecl>(&decl);
      return function != nullptr && (var == nullptr || !var->isInitCapture()) &&
             declaresSameEntity(dyn_cast_or_null<FunctionDecl>(decl.getParentFunctionOrMethod()), function);
    }
    // Whether binding a reference to the operand, as std::ignore does, needs more than discarding it. This reads
    // a bit-field, and requires the definition of a static data member.
    bool needsMoreAsReference(Expr const& operand)
    {
      auto const* expr = operand.IgnoreParens();

      if (!expr->isGLValue())
      {
        return false;
      }

      if (auto const* comma = dyn_cast<BinaryOperator>(expr); comma != nullptr && comma->getOpcode() == BO_Comma)
      {
        return needsMoreAsReference(*comma->getRHS());
      }

      if (auto const* conditional = dyn_cast<ConditionalOperator>(expr); conditional != nullptr)
      {
        return needsMoreAsReference(*conditional->getTrueExpr()) || needsMoreAsReference(*conditional->getFalseExpr());
      }

      auto const* member = dyn_cast<MemberExpr>(expr);
      auto const* constant = member != nullptr ? dyn_cast<VarDecl>(member->getMemberDecl()) : nullptr;
      return expr->refersToBitField() || (constant != nullptr && constant->getDefinition() == nullptr);
    }
  } // namespace

  void UnusedSuppressionStyleCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;
    auto const voidCast =
      mapAnyOf(cStyleCastExpr, cxxStaticCastExpr, cxxFunctionalCastExpr).with(hasType(voidType())).bind("cast");
    // Match the reference directly so that std::ignore = read(value) remains valid.
    auto const readVar = declRefExpr(to(valueDecl(anyOf(varDecl(), bindingDecl())).bind("readVar")));
    auto const assignment =
      cxxOperatorCallExpr(hasOverloadedOperatorName("="),
                          hasArgument(0, declRefExpr(to(varDecl(hasName("ignore"), isInStdNamespace())))),
                          hasArgument(1, ignoringParenImpCasts(readVar)))
        .bind("ignoreAssign");
    // In a larger expression the void type itself can affect overload resolution or validity.
    auto const statement = hasParent(stmt(anyOf(compoundStmt(unless(hasParent(stmtExpr()))), isStatementParent())));
    auto const suppression = expr(anyOf(voidCast, assignment));
    finder->addMatcher(
      traverse(TK_IgnoreUnlessSpelledInSource,
               expr(ignoringParens(suppression), statement, forCallable(functionDecl().bind("function")))),
      this);
  }

  void UnusedSuppressionStyleCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const* function = result.Nodes.getNodeAs<FunctionDecl>("function");

    if (auto const* ignoreAssign = result.Nodes.getNodeAs<CXXOperatorCallExpr>("ignoreAssign"); ignoreAssign != nullptr)
    {
      SourceLocation const loc = ignoreAssign->getBeginLoc();
      auto const* readVar = result.Nodes.getNodeAs<ValueDecl>("readVar");

      if (!isUserFileLocation(loc, sm) || isMarkedUnused(*readVar) || !isDeclaredIn(function, *readVar))
      {
        return;
      }

      diag(loc,
           "'std::ignore = %0' suppresses unused warnings; use [[maybe_unused]] "
           "on the declaration instead and reserve std::ignore for discarding "
           "return values")
        << readVar->getName();
      return;
    }

    auto const* cast = result.Nodes.getNodeAs<ExplicitCastExpr>("cast");

    if (cast == nullptr)
    {
      return;
    }

    SourceLocation const loc = cast->getBeginLoc();

    if (!isUserFileLocation(loc, sm))
    {
      return;
    }

    auto const* subExpr = cast->getSubExpr();

    if (subExpr == nullptr || subExpr->isTypeDependent() || subExpr->getType()->isVoidType() ||
        subExpr->containsUnexpandedParameterPack() || subExpr->IgnoreParenImpCasts()->getType().isVolatileQualified() ||
        needsMoreAsReference(*subExpr))
    {
      return;
    }

    if (auto const* literal = dyn_cast<IntegerLiteral>(subExpr->IgnoreParenImpCasts());
        literal != nullptr && literal->getValue().isZero())
    {
      return;
    }

    auto castSpelling = StringRef{"'void(expr)'"};

    if (isa<CStyleCastExpr>(cast))
    {
      castSpelling = "'(void)expr'";
    }
    else if (isa<CXXStaticCastExpr>(cast))
    {
      castSpelling = "'static_cast<void>(expr)'";
    }

    if (auto const* vd = getSuppressedVar(*subExpr); vd != nullptr)
    {
      if (isMarkedUnused(*vd) || !isDeclaredIn(function, *vd))
      {
        return;
      }

      diag(loc,
           "void cast %0 suppresses unused warnings; use [[maybe_unused]] on "
           "the declaration or an anonymous parameter instead")
        << castSpelling;
      return;
    }

    diag(loc, "void cast %0 discards a value; use 'std::ignore = ...' instead") << castSpelling;
  }
} // namespace clang::tidy::aobus
