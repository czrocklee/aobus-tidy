// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#pragma once

#include "PathSourceScope.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

#include <string>

namespace clang::tidy::aobus
{
  class ExplicitPathConversionCheck : public ClangTidyCheck
  {
  public:
    ExplicitPathConversionCheck(StringRef name, ClangTidyContext* context);

    void storeOptions(ClangTidyOptions::OptionMap& options) override;
    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus17; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;

  private:
    PathSourceScope const _sourceScope;
    std::string const _constructionAdvice;
    std::string const _conversionAdvice;
  };
} // namespace clang::tidy::aobus
