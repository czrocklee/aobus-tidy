// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ImplicitBoolConversionInInitCheck.h"

#include "LookupScope.h"
#include "analysis/Conversions.h"
#include "analysis/LookupIndex.h"
#include "analysis/SemaQuery.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclarationName.h>
#include <clang/AST/Expr.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/AST/UnresolvedSet.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/OperatorKinds.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Sema/Scope.h>
#include <clang/Sema/Sema.h>
#include <llvm/ADT/STLExtras.h>

#include <array>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    // An operator template can deduce T from the enum and then accept 0 through a converting constructor,
    // as in operator!=(T value, Mask<decltype(value)>). Let Clang resolve the proposed comparison.
    bool isBuiltinComparison(DeclRefExpr const& variable)
    {
      auto* sema = semaFor(variable.getDecl()->getASTContext());

      if (sema == nullptr)
      {
        return false;
      }

      auto query = SemaQuery{*sema, DynTypedNode::create(variable)};
      auto const loc = variable.getExprLoc();
      auto const zero = sema->ActOnIntegerConstant(loc, 0);
      auto* value = query.writtenArgument(variable);

      if (!zero.isUsable() || value == nullptr)
      {
        return false;
      }

      // A null scope would limit operator lookup to the enum's associated namespace.
      auto scope = LookupScope{*sema, sema->CurContext->getEnclosingNamespaceContext(), variable};
      auto operators = UnresolvedSet<4>{};
      sema->LookupBinOp(scope.get(), loc, BO_NE, operators);

      for (auto const* declaration : scope.get()->decls())
      {
        auto const* imported = dyn_cast<UsingDecl>(declaration);

        if (imported == nullptr)
        {
          continue;
        }

        auto const op = imported->getDeclName().getCXXOverloadedOperator();

        if (op == OO_ExclaimEqual || (op == OO_EqualEqual && sema->getLangOpts().CPlusPlus20))
        {
          for (auto* shadow : imported->shadows())
          {
            operators.addDecl(shadow);
          }
        }
      }

      auto const comparison = sema->CreateOverloadedBinOp(loc, BO_NE, operators, value, zero.get());
      return comparison.isUsable() && !query.hasFailed() && isa<BinaryOperator>(comparison.get());
    }

    // An operator for the enumeration would replace the built-in comparison. An operator == also provides !=.
    bool hasComparisonOperator(QualType type, ASTContext const& context, LookupIndex& index)
    {
      auto const matches = [&](QualType value, QualType zero)
      {
        // A dependent parameter such as Box<T> need not accept the enum. The other operand is a literal zero.
        return ASTContext::hasSameUnqualifiedType(value, type) ||
               (value->isDependentType() && canPassArgument(type, value) &&
                (zero->isAnyPointerType() || canPassArgument(context.IntTy, zero)));
      };
      auto const accepts = [&](NamedDecl const& declaration)
      {
        auto const* function = declaration.getUnderlyingDecl()->getAsFunction();

        if (function == nullptr || function->getNumParams() != 2)
        {
          return false;
        }

        auto const left = function->getParamDecl(0)->getType().getNonReferenceType();
        auto const right = function->getParamDecl(1)->getType().getNonReferenceType();
        return matches(left, right) || matches(right, left);
      };
      return llvm::any_of(
        std::array{OO_ExclaimEqual, OO_EqualEqual},
        [&](OverloadedOperatorKind kind)
        { return index.hasNamespaceMember(context, context.DeclarationNames.getCXXOperatorName(kind), accepts); });
    }
  } // namespace

  void ImplicitBoolConversionInInitCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;
    auto const declaration = declStmt(hasSingleDecl(varDecl(unless(decompositionDecl())).bind("initVar")));
    auto const reference = declRefExpr(to(varDecl(equalsBoundNode("initVar")))).bind("bareVar");
    finder->addMatcher(
      ifStmt(anyOf(hasInitStatement(declaration),
                   allOf(unless(hasInitStatement(anything())), hasConditionVariableStatement(declaration))),
             hasCondition(implicitCastExpr(hasImplicitDestinationType(booleanType()),
                                           hasSourceExpression(ignoringParenImpCasts(reference)))
                            .bind("cast")),
             unless(isInTemplateInstantiation()))
        .bind("if"),
      this);
  }

  void ImplicitBoolConversionInInitCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* cast = result.Nodes.getNodeAs<ImplicitCastExpr>("cast");
    auto const* bareVar = result.Nodes.getNodeAs<DeclRefExpr>("bareVar");
    auto const* conditionVar = result.Nodes.getNodeAs<IfStmt>("if")->getConditionVariable();

    auto const loc = bareVar->getBeginLoc();
    auto const& sm = *result.SourceManager;

    // Clang puts the implicit test at the declared name. For a separate test, the same spelling
    // means that a macro used one argument both to declare and to test the variable.
    if (sm.isMacroBodyExpansion(loc) || sm.isInSystemHeader(loc) ||
        (conditionVar != nullptr ? conditionVar->getBeginLoc().isMacroID()
                                 : sm.getSpellingLoc(loc) == sm.getSpellingLoc(bareVar->getDecl()->getLocation())))
    {
      return;
    }

    // Diagnose only conversions with a known explicit comparison form.
    auto comparison = StringRef{};

    switch (cast->getCastKind())
    {
      case CK_PointerToBoolean:
      case CK_MemberPointerToBoolean: comparison = "!= nullptr"; break;
      case CK_IntegralToBoolean:
      case CK_FloatingToBoolean: comparison = "!= 0"; break;
      default: return;
    }

    if (auto const type = cast->getSubExpr()->getType(); type->isEnumeralType())
    {
      // Resolving a comparison can instantiate templates. Wait until the matchers have finished.
      if (!hasComparisonOperator(type, *result.Context, _lookupIndex))
      {
        _enumConditions.push_back({.variable = bareVar, .declaration = conditionVar});
      }

      return;
    }

    // Decayed arrays, function references and nullptr_t have a fixed truth value.
    if (conditionVar != nullptr && cast->getCastKind() == CK_PointerToBoolean && !bareVar->getType()->isPointerType())
    {
      return;
    }

    diagnose(*bareVar, conditionVar, comparison);
  }

  void ImplicitBoolConversionInInitCheck::onEndOfTranslationUnit()
  {
    for (auto const& [variable, declaration] : _enumConditions)
    {
      if (isBuiltinComparison(*variable))
      {
        diagnose(*variable, declaration, "!= 0");
      }
    }

    _enumConditions.clear();
  }

  void ImplicitBoolConversionInInitCheck::diagnose(DeclRefExpr const& variable,
                                                   VarDecl const* condition,
                                                   StringRef comparison)
  {
    auto const loc = variable.getBeginLoc();

    if (condition != nullptr)
    {
      diag(loc, "implicit conversion to bool in if-statement condition; keep the declaration and append '; %0 %1'")
        << condition->getName() << comparison;
      return;
    }

    diag(loc,
         "implicit conversion to bool in if-statement condition is forbidden; use an "
         "explicit '%0' comparison instead")
      << comparison;
  }
} // namespace clang::tidy::aobus
