// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/TemplateBase.h>
#include <clang/Basic/LLVM.h>

namespace clang::tidy::aobus
{
  bool isFlatValueAggregate(CXXRecordDecl const& record);
  ArrayRef<TemplateArgument> standardValueArguments(NamedDecl const* decl, ArrayRef<TemplateArgument> arguments);
} // namespace clang::tidy::aobus
