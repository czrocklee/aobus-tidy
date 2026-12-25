// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once
#include <clang-tidy/ClangTidyCheck.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <llvm/ADT/EquivalenceClasses.h>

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

  private:
    bool isConnectedToExternC(ValueDecl const& decl);

    // Declarations whose types have to agree, such as a pointer and the variable that it points to. Those that an
    // extern "C" function fixes belong to the class of the null pointer.
    llvm::EquivalenceClasses<ValueDecl const*> _connections;
    bool _hasConnections = false;
  };
} // namespace clang::tidy::aobus
