// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/Expr.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>

#include <vector>

namespace clang
{
  class CallExpr;
} // namespace clang

namespace clang::tidy::aobus
{
  class PointerNamingConventionCheck : public ClangTidyCheck
  {
  public:
    PointerNamingConventionCheck(StringRef name, ClangTidyContext* context);
    void storeOptions(ClangTidyOptions::OptionMap& options) override;
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;

  private:
    bool isManagedPointer(Expr const& initializer) const;

    std::vector<StringRef> _managedPointerTypes;
    std::vector<StringRef> _hungarianPrefixes;
    StringRef _managedPointerSuffix;
  };
} // namespace clang::tidy::aobus
