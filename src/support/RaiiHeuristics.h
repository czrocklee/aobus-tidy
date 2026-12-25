// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/SmallPtrSet.h>

#include <cstdint>
#include <vector>

namespace clang::tidy::aobus
{
  bool containsQualifiedName(ArrayRef<StringRef> names, StringRef qualifiedName);

  class RaiiHeuristics
  {
  public:
    explicit RaiiHeuristics(ClangTidyCheck::OptionsView const& options);
    void storeOptions(ClangTidyCheck::OptionsView const& options, ClangTidyOptions::OptionMap& map) const;

    bool hasConfiguredNames() const { return !_types.empty() || !_suffixes.empty(); }
    bool matchesConfiguredName(StringRef name) const;
    bool isScopedOrRaiiType(QualType type, ASTContext& context) const;
    bool isRaiiOwner(CXXRecordDecl const& record) const;

  private:
    enum class Requirement : std::uint8_t
    {
      Scoped,
      Owned,
      NoncopyableOwner,
    };

    bool isRaiiOwner(CXXRecordDecl const& record, llvm::SmallPtrSetImpl<Type const*>& visited) const;
    bool matchesResource(QualType type,
                         ASTContext& context,
                         Requirement requirement,
                         llvm::SmallPtrSetImpl<Type const*>& visited) const;

    // OptionsView refers to the context's option strings for this translation unit.
    std::vector<StringRef> _types;
    std::vector<StringRef> _suffixes;
  };
} // namespace clang::tidy::aobus
