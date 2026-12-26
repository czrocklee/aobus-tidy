// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/Basic/LLVM.h>

#include <optional>

namespace clang
{
  class ASTContext;
  class QualType;
} // namespace clang

namespace clang::tidy::aobus
{
  /// The value of a trait of the standard library, such as std::is_invocable<T, int>::value. Nothing if a type depends
  /// on a template parameter, if the translation unit does not declare the trait, or if Clang reports an error.
  ///
  /// This instantiates templates. Wait until the matchers have finished, see SemaQuery.
  std::optional<bool> evaluateStandardTrait(StringRef name, ArrayRef<QualType> arguments, ASTContext const& context);
} // namespace clang::tidy::aobus
