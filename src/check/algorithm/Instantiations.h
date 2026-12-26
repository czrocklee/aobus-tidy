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

  /// Report a call or comparison once if all its instantiations and pack elements agree on the advice.
  /// Pass all findings for the check at the end of the translation unit.
  void reportUnanimous(ClangTidyCheck& check, ASTContext* context, llvm::ArrayRef<Finding> findings);
} // namespace clang::tidy::aobus
