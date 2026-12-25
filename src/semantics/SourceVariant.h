// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLFunctionalExtras.h>

#include <optional>
#include <string>
#include <vector>

namespace clang
{
  class ASTContext;
  class Sema;
} // namespace clang

namespace clang::tidy::aobus
{
  struct FileReplacement final
  {
    std::string path;
    std::string text;
  };

  /// Compiles the translation unit again as if some files had another text, and passes the result to `inspect` if it is
  /// valid. Returns the errors with their notes, or nothing if Clang cannot repeat the compilation. If a class is
  /// incomplete in the new text, it also counts as an error to delete an object of this class, or that the meaning of
  /// other code can depend on its definition. This takes about as long as the original compilation.
  std::optional<std::vector<std::string>> compileVariant(ASTContext const& context,
                                                         llvm::ArrayRef<FileReplacement> replacements,
                                                         llvm::function_ref<void(Sema&)> inspect);
} // namespace clang::tidy::aobus
