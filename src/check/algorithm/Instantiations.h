// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/StringRef.h>

namespace clang
{
  class ASTContext;
  class Expr;
} // namespace clang

namespace clang::tidy
{
  class ClangTidyCheck;
} // namespace clang::tidy

namespace clang::tidy::aobus
{
  /// What a check wants to say about an expression.
  struct Finding final
  {
    Expr const* expression = nullptr;
    llvm::StringRef message;
  };

  /// Reports what is right for all instantiations of a template. The same code can do something else in another
  /// instantiation, so this drops a finding if any of them lacks one at the same place. Call it at the end of the
  /// translation unit with the findings in all instantiations.
  void reportUnanimous(ClangTidyCheck& check, ASTContext* context, llvm::ArrayRef<Finding> findings);
} // namespace clang::tidy::aobus
