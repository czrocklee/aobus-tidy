// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "AlgorithmMatch.h"

#include "RangeAlgorithms.h"
#include "analysis/Equivalence.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/IdentifierTable.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/OperatorKinds.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>

namespace clang::tidy::aobus::algorithm
{
  bool isEditable(Expr const& expr, SourceManager const& sm)
  {
    auto begin = expr.getBeginLoc();
    auto end = expr.getEndLoc();

    if (begin.isInvalid() || end.isInvalid())
    {
      return false;
    }

    while (begin.isMacroID() || end.isMacroID())
    {
      // Both ends of one argument expand where the macro names its parameter.
      if (!sm.isMacroArgExpansion(begin) || !sm.isMacroArgExpansion(end) ||
          sm.getImmediateExpansionRange(begin).getBegin() != sm.getImmediateExpansionRange(end).getBegin())
      {
        return false;
      }

      begin = sm.getImmediateSpellingLoc(begin);
      end = sm.getImmediateSpellingLoc(end);
    }

    return true;
  }

  namespace
  {
    // Only an unqualified call to an inherited end() can ignore the conversion to its declaring base.
    Expr const* objectPath(Expr const& expression, bool inheritedEnd = false)
    {
      auto const* node = expression.IgnoreParens();

      while (auto const* cast = dyn_cast<ImplicitCastExpr>(node))
      {
        if (auto const kind = cast->getCastKind();
            kind != CK_NoOp && kind != CK_LValueToRValue &&
            (!inheritedEnd || (kind != CK_DerivedToBase && kind != CK_UncheckedDerivedToBase)))
        {
          break;
        }

        node = cast->getSubExpr()->IgnoreParens();
      }

      return node;
    }

    bool isInStdRanges(Decl const& declaration)
    {
      auto const* space = dyn_cast<NamespaceDecl>(declaration.getDeclContext()->getRedeclContext());

      while (space != nullptr && space->isInline())
      {
        space = dyn_cast<NamespaceDecl>(space->getParent());
      }

      return space != nullptr && space->getName() == "ranges" && space->isInStdNamespace();
    }

    struct RangeAccess final
    {
      Expr const* range = nullptr;
      NamedDecl const* accessor = nullptr;
    };

    RangeAccess findAccess(Expr const& expr)
    {
      auto const* call = dyn_cast<CallExpr>(expr.IgnoreUnlessSpelledInSource());

      if (call == nullptr)
      {
        return {};
      }

      if (auto const* member = dyn_cast<CXXMemberCallExpr>(call); member != nullptr)
      {
        return member->getNumArgs() == 0
                 ? RangeAccess{.range = member->getImplicitObjectArgument(), .accessor = member->getMethodDecl()}
                 : RangeAccess{};
      }

      if (auto const* object = dyn_cast<CXXOperatorCallExpr>(call); object != nullptr)
      {
        // std::ranges::begin and its relatives are function objects.
        auto const* callee = dyn_cast<DeclRefExpr>(object->getArg(0)->IgnoreParenImpCasts());
        return object->getOperator() == OO_Call && object->getNumArgs() == 2 && callee != nullptr &&
                   isInStdRanges(*callee->getDecl())
                 ? RangeAccess{.range = object->getArg(1), .accessor = callee->getDecl()}
                 : RangeAccess{};
      }

      auto const* function = call->getDirectCallee();
      return call->getNumArgs() == 1 && function != nullptr && function->isInStdNamespace()
               ? RangeAccess{.range = call->getArg(0), .accessor = function}
               : RangeAccess{};
    }

    Expr const* accessedRange(Expr const& expr, StringRef name, StringRef constName)
    {
      auto const [range, accessor] = findAccess(expr);
      return accessor != nullptr && accessor->getIdentifier() != nullptr &&
                 (accessor->getName() == name || accessor->getName() == constName)
               ? range
               : nullptr;
    }
  } // namespace

  Expr const* beginRange(Expr const& expr)
  {
    return accessedRange(expr, "begin", "cbegin");
  }

  Expr const* endRange(Expr const& expr)
  {
    return accessedRange(expr, "end", "cend");
  }

  bool isConstBegin(Expr const& expr)
  {
    return accessedRange(expr, "cbegin", "cbegin") != nullptr;
  }

  bool isStableRange(Expr const& range, Expr const* sameAs)
  {
    auto const* left = objectPath(range);
    auto const* right = sameAs != nullptr ? objectPath(*sameAs) : left;

    // A field declaration alone doesn't distinguish a.items from b.items.
    // Follow the entire path, stopping at calls (including overloaded ->).
    while (true)
    {
      if (left->getType().isVolatileQualified() || right->getType().isVolatileQualified())
      {
        return false;
      }

      auto const* field = dyn_cast<MemberExpr>(left);

      if (field == nullptr)
      {
        break;
      }

      auto const* peer = dyn_cast<MemberExpr>(right);

      if (peer == nullptr || !isa<FieldDecl>(field->getMemberDecl()) ||
          field->getMemberDecl() != peer->getMemberDecl() || field->isArrow() != peer->isArrow())
      {
        return false;
      }

      left = objectPath(*field->getBase());
      right = objectPath(*peer->getBase());
    }

    if (isa<CXXThisExpr>(left))
    {
      return isa<CXXThisExpr>(right);
    }

    auto const* first = dyn_cast<DeclRefExpr>(left);
    auto const* second = dyn_cast<DeclRefExpr>(right);
    return first != nullptr && second != nullptr && isa<VarDecl, BindingDecl>(first->getDecl()) &&
           first->getDecl()->getCanonicalDecl() == second->getDecl()->getCanonicalDecl();
  }

  Expr const* findComparison(ast_matchers::BoundNodes const& nodes)
  {
    for (auto const* name : {"equal", "unequal", "greater"})
    {
      if (auto const* comparison = nodes.getNodeAs<Expr>(name); comparison != nullptr)
      {
        return comparison;
      }
    }

    return nullptr;
  }

  bool isEditableComparison(ast_matchers::BoundNodes const& nodes, SourceManager const& sm)
  {
    // A sentinel comparison can return a proxy or a reference, but the replacement returns bool by value.
    auto const* comparison = findComparison(nodes);
    return comparison->isPRValue() && comparison->getType()->isBooleanType() && isEditable(*comparison, sm);
  }

  bool isMultipassRange(Expr const& range, ASTContext& context)
  {
    return !ast_matchers::match(ast_matchers::expr(multipassRange()), range, context).empty();
  }

  QualType rangeValueType(QualType range, ASTContext const& context)
  {
    if (auto const* array = context.getAsArrayType(range); array != nullptr)
    {
      return array->getElementType();
    }

    auto const* record = range->getAsCXXRecordDecl();
    auto const* value = record->lookup(&context.Idents.get("value_type")).find_first<TypedefNameDecl>();
    return value != nullptr ? value->getUnderlyingType() : QualType{};
  }

  bool isEndOfSearchRange(ast_matchers::BoundNodes const& nodes, ASTContext const& context)
  {
    auto const* range = nodes.getNodeAs<Expr>("range");
    auto const* end = nodes.getNodeAs<CallExpr>("end");
    auto const* endRange = nodes.getNodeAs<Expr>("endRange");

    if (auto const* member = dyn_cast<MemberExpr>(end->getCallee()->IgnoreParens());
        member != nullptr && !member->hasQualifier())
    {
      endRange = objectPath(*endRange, true);
    }

    if (!isStableRange(*range, endRange))
    {
      return false;
    }

    auto const* record = range->getType()->getAsCXXRecordDecl();
    bool const standard = record == nullptr || record->isInStdNamespace();
    bool const usesCend = standard && accessedRange(*end, "cend", "cend") != nullptr;
    bool const contains = nodes.getNodeAs<CallExpr>("find") != nullptr;

    // A standard container's cend() names the same position, but can select a different comparison.
    return hasStableSearchComparison(*findComparison(nodes), *end, usesCend, contains) &&
           (standard || compareWithRangeEnd(*end, *range, context) == Equivalence::Same);
  }
} // namespace clang::tidy::aobus::algorithm
