// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLFunctionalExtras.h>

#include <cstddef>

namespace clang::tidy::aobus
{
  /// Whether every class stored by value is a trivial aggregate with only arithmetic or enum leaves.
  bool hasOnlyValueAggregates(QualType type);
  ArrayRef<TemplateArgument> standardValueArguments(NamedDecl const* decl, ArrayRef<TemplateArgument> arguments);
  /// The type at this position, or null for a missing argument, a pack or a non-type argument.
  QualType typeArgumentAt(ArrayRef<TemplateArgument> arguments, std::size_t index);
  /// The types among the arguments, including those in packs, such as the arguments of std::tuple.
  SmallVector<QualType, 4> typeArguments(ArrayRef<TemplateArgument> arguments);
  /// Whether an object of the type is, or contains, an object of a wanted class. This looks into bases, members and
  /// arrays, but not behind pointers, and also finds what only one member of a union is.
  bool containsClass(QualType type, llvm::function_ref<bool(CXXRecordDecl const&)> isWanted);
} // namespace clang::tidy::aobus
