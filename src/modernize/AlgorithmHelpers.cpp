// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "AlgorithmHelpers.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>

namespace clang::tidy::aobus::algorithm
{
  bool isFileSpelled(Expr const& expr)
  {
    auto const source = expr.getSourceRange();
    return source.isValid() && source.getBegin().isFileID() && source.getEnd().isFileID();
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
  } // namespace

  bool isStableRange(Expr const& range, Expr const* sameAs)
  {
    auto const* left = objectPath(range);
    auto const* right = sameAs != nullptr ? objectPath(*sameAs) : left;

    // A field declaration alone doesn't distinguish a.items from b.items.
    // Follow the entire path, stopping at calls (including overloaded ->).
    while (auto const* field = dyn_cast<MemberExpr>(left))
    {
      auto const* peer = dyn_cast<MemberExpr>(right);

      if (peer == nullptr || !isa<FieldDecl>(field->getMemberDecl()) ||
          field->getMemberDecl() != peer->getMemberDecl() || field->isArrow() != peer->isArrow())
      {
        return false;
      }

      left = objectPath(*field->getBase());
      right = objectPath(*peer->getBase());

      if (left->getType().isVolatileQualified() || right->getType().isVolatileQualified())
      {
        return false;
      }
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

  bool isEndOfSearchRange(ast_matchers::BoundNodes const& nodes)
  {
    auto const* range = nodes.getNodeAs<Expr>("range");

    if (!isStableRange(*range, nodes.getNodeAs<Expr>("endRange")))
    {
      return false;
    }

    // A custom range's cend() need not be the sentinel used by the search.
    if (nodes.getNodeAs<NamedDecl>("accessor")->getName() != "cend")
    {
      return true;
    }

    auto const* record = range->getType()->getAsCXXRecordDecl();
    return record != nullptr && record->isInStdNamespace();
  }
} // namespace clang::tidy::aobus::algorithm
