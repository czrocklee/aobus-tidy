// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <llvm/ADT/STLFunctionalExtras.h>

#include <cstdint>
#include <string>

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
    // Byte range of the generated forward declarations in text, excluding any surrounding original code.
    std::uint32_t declarationOffset;
    std::uint32_t declarationLength;
  };

  /// Returns true only if the translation unit recompiles with `replacement` and `inspect` accepts it. Deleting an
  /// incomplete object or relying on a missing definition also disqualifies the replacement.
  bool isAcceptableVariant(ASTContext const& context,
                           FileReplacement const& replacement,
                           llvm::function_ref<bool(Sema&)> inspect);
} // namespace clang::tidy::aobus
