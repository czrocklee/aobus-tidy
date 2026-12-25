// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/Basic/LLVM.h>

namespace clang::tidy::aobus
{
  bool isSpecializationOf(CXXRecordDecl const& record, ClassTemplateDecl const& primary);

  // Neither unqualified lookup nor deduction looks into dependent bases.
  bool hasSpecializedBase(CXXRecordDecl const& record, ClassTemplateDecl const& primary);

  struct Construction final
  {
    ClassTemplateSpecializationDecl const& specialization;
    // Declared in the primary template.
    CXXConstructorDecl const& constructor;
    CXXConstructExpr const& expression;
    ArrayRef<Expr const*> arguments;
    // Whether the constructor's arguments determine the template arguments.
    bool isConstructorDeducible = true;
    bool isDirect = true;
  };

  // Without template arguments, every constructor and guide of the primary
  // template competes. Whether the preferred one certainly deduces the same
  // specialization. Types that this model does not cover count as a no.
  bool canDeduceSpecialization(Construction const& construction);
} // namespace clang::tidy::aobus
