// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ImplicitBoolConversionInInitCheck.h"

#include "support/LookupIndex.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclarationName.h>
#include <clang/AST/Expr.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/OperatorKinds.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/STLExtras.h>

#include <array>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    // An operator for the enumeration would replace the built-in comparison. An operator == also provides !=.
    bool hasComparisonOperator(QualType type, ASTContext const& context, LookupIndex& index)
    {
      auto const accepts = [type](NamedDecl const& declaration)
      {
        auto const* function = declaration.getUnderlyingDecl()->getAsFunction();
        return function != nullptr && llvm::any_of(function->parameters(),
                                                   [type](ParmVarDecl const* parameter)
                                                   {
                                                     auto const accepted = parameter->getType().getNonReferenceType();
                                                     return accepted->isDependentType() ||
                                                            ASTContext::hasSameUnqualifiedType(accepted, type);
                                                   });
      };
      return llvm::any_of(
        std::array{OO_ExclaimEqual, OO_EqualEqual},
        [&](OverloadedOperatorKind kind)
        { return index.hasNamespaceMember(context, context.DeclarationNames.getCXXOperatorName(kind), accepts); });
    }
  } // namespace

  ImplicitBoolConversionInInitCheck::ImplicitBoolConversionInInitCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
  {
  }

  void ImplicitBoolConversionInInitCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(
      ifStmt(hasInitStatement(declStmt(hasSingleDecl(varDecl().bind("initVar")))),
             hasCondition(implicitCastExpr(hasImplicitDestinationType(booleanType()),
                                           hasSourceExpression(ignoringParenImpCasts(
                                             declRefExpr(to(varDecl(equalsBoundNode("initVar")))).bind("bareVar"))))
                            .bind("cast")),
             unless(isInTemplateInstantiation())),
      this);
  }

  void ImplicitBoolConversionInInitCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* cast = result.Nodes.getNodeAs<ImplicitCastExpr>("cast");
    auto const* bareVar = result.Nodes.getNodeAs<DeclRefExpr>("bareVar");

    if (cast == nullptr || bareVar == nullptr)
    {
      return;
    }

    auto const loc = bareVar->getBeginLoc();
    auto const& sm = *result.SourceManager;

    // A macro can also use one argument both to name the variable and to test it.
    if (sm.isMacroBodyExpansion(loc) || sm.isInSystemHeader(loc) ||
        sm.getSpellingLoc(loc) == sm.getSpellingLoc(bareVar->getDecl()->getLocation()))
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

    if (auto const type = cast->getSubExpr()->getType();
        type->isEnumeralType() && hasComparisonOperator(type, *result.Context, _lookupIndex))
    {
      return;
    }

    diag(loc,
         "implicit conversion to bool in if-statement condition is forbidden; use an "
         "explicit '%0' comparison instead")
      << comparison;
  }
} // namespace clang::tidy::aobus
