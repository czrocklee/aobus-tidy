// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>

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
    // OptionsView refers to the context's option strings for this translation unit.
    std::vector<StringRef> _types;
    std::vector<StringRef> _suffixes;
  };
} // namespace clang::tidy::aobus
