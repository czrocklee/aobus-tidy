// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "analysis/LookupIndex.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

#include <vector>

namespace clang
{
  class DeclRefExpr;
  class VarDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Checks built-in conversions to bool when an if statement declares and tests the same variable.
  class ImplicitBoolConversionInInitCheck : public ClangTidyCheck
  {
  public:
    using ClangTidyCheck::ClangTidyCheck;

    bool isLanguageVersionSupported(LangOptions const& langOpts) const override { return langOpts.CPlusPlus17; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    struct EnumCondition final
    {
      DeclRefExpr const* variable;
      VarDecl const* declaration;
    };

    void diagnose(DeclRefExpr const& variable, VarDecl const* condition, StringRef comparison);

    LookupIndex _lookupIndex;
    std::vector<EnumCondition> _enumConditions;
  };
} // namespace clang::tidy::aobus
