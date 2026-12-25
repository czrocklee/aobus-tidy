// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once
#include <clang-tidy/ClangTidyCheck.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/SmallPtrSet.h>

namespace clang
{
  class ValueDecl;
} // namespace clang

namespace clang::ast_matchers
{
  class MatchFinder;
} // namespace clang::ast_matchers

namespace clang::tidy
{
  class ClangTidyContext;
} // namespace clang::tidy

namespace clang::tidy::aobus
{
  /// Prefers sized integers in declarations and explicit casts. The exemption for
  /// `main` covers its signature, not its body. Direct calls to `extern "C"`
  /// functions can exempt argument declarations, not casts at the call site.
  class UseSizedIntegerTypesCheck : public ClangTidyCheck
  {
  public:
    UseSizedIntegerTypesCheck(StringRef name, ClangTidyContext* context);

    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus11; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    bool isPassedToExternC(ValueDecl const& decl);

    // Every declaration that this translation unit passes to an extern "C" function, or whose pointer or
    // reference comes from one, and the location of its type specifier.
    llvm::SmallPtrSet<ValueDecl const*, 16> _externCArguments;
    llvm::SmallDenseSet<SourceLocation, 16> _externCTypes;
    bool _hasExternCArguments = false;
  };
} // namespace clang::tidy::aobus
