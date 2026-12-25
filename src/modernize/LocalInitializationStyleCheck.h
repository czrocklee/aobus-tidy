// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

#include <vector>

namespace clang
{
  class ASTContext;
  class VarDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Checks initialization style for automatic locals, including redundant wrapping of
  /// a same-type enumerator. Only primitive rules extend to namespace-scope variables,
  /// static data members, and static locals. Diagnostics do not offer automatic fixes.
  class LocalInitializationStyleCheck : public ClangTidyCheck
  {
  public:
    LocalInitializationStyleCheck(StringRef name, ClangTidyContext* context)
      : ClangTidyCheck{name, context}
    {
    }

    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus17; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    ASTContext* _context = nullptr;
    // The variables of class types whose declaration could use auto.
    std::vector<VarDecl const*> _candidates;
  };
} // namespace clang::tidy::aobus
