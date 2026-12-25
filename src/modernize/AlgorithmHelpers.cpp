// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "AlgorithmHelpers.h"

#include "support/QualifiedNames.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/OperatorKinds.h>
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
    // Preserve derived-to-base casts: explicitly selecting a base can change
    // which subobject or end() implementation we are looking at.
    Expr const* objectPath(Expr const& expression)
    {
      auto const* node = expression.IgnoreParens();

      while (auto const* cast = dyn_cast<ImplicitCastExpr>(node))
      {
        if (cast->getCastKind() != CK_NoOp && cast->getCastKind() != CK_LValueToRValue)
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

    Expr const* accessedRange(Expr const& expr, StringRef name, StringRef constName)
    {
      auto const* call = dyn_cast<CallExpr>(expr.IgnoreUnlessSpelledInSource());

      if (call == nullptr)
      {
        return nullptr;
      }

      auto const isAccessor = [&](NamedDecl const* accessor)
      {
        return accessor != nullptr && accessor->getIdentifier() != nullptr &&
               (accessor->getName() == name || accessor->getName() == constName);
      };

      if (auto const* member = dyn_cast<CXXMemberCallExpr>(call); member != nullptr)
      {
        return member->getNumArgs() == 0 && isAccessor(member->getMethodDecl()) ? member->getImplicitObjectArgument()
                                                                                : nullptr;
      }

      if (auto const* object = dyn_cast<CXXOperatorCallExpr>(call); object != nullptr)
      {
        // std::ranges::begin and its relatives are function objects.
        auto const* callee = dyn_cast<DeclRefExpr>(object->getArg(0)->IgnoreParenImpCasts());
        return object->getOperator() == OO_Call && object->getNumArgs() == 2 && callee != nullptr &&
                   isInStdRanges(*callee->getDecl()) && isAccessor(callee->getDecl())
                 ? object->getArg(1)
                 : nullptr;
      }

      auto const* function = call->getDirectCallee();
      return call->getNumArgs() == 1 && function != nullptr && function->isInStdNamespace() && isAccessor(function)
               ? call->getArg(0)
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

  namespace
  {
    // Whether the first parameter of a function can take an object of the class.
    bool canAccept(NamedDecl const& declaration, CXXRecordDecl const& record)
    {
      auto const* function = declaration.getUnderlyingDecl()->getAsFunction();

      if (function == nullptr || function->param_empty())
      {
        return false;
      }

      auto const type = function->getParamDecl(0)->getType().getNonReferenceType();
      auto const* parameter = type->getAsCXXRecordDecl();
      return type->isDependentType() ||
             (parameter != nullptr && (declaresSameEntity(parameter, &record) || record.isDerivedFrom(parameter)));
    }
  } // namespace

  bool isEndOfSearchRange(ast_matchers::BoundNodes const& nodes)
  {
    auto const* range = nodes.getNodeAs<Expr>("range");

    if (!isStableRange(*range, nodes.getNodeAs<Expr>("endRange")))
    {
      return false;
    }

    auto const* accessor = nodes.getNodeAs<NamedDecl>("accessor");
    auto const* record = range->getType()->getAsCXXRecordDecl();

    if (record != nullptr && record->isInStdNamespace())
    {
      return true;
    }

    // A custom range's cend() need not be the sentinel used by the search.
    if (accessor->getName() == "cend")
    {
      return false;
    }

    // The search calls a free end() if the member does not return a sentinel.
    return record == nullptr || isa<VarDecl>(accessor) ||
           !hasNamespaceMember(
             accessor->getASTContext(),
             accessor->getASTContext().DeclarationNames.getIdentifier(&accessor->getASTContext().Idents.get("end")),
             [record](NamedDecl const& declaration) { return canAccept(declaration, *record); });
  }
} // namespace clang::tidy::aobus::algorithm
