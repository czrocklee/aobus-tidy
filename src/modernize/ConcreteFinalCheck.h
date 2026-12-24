// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

namespace clang::tidy::aobus
{
  /// Suggests `final` for private nested records and records declared directly in
  /// anonymous namespaces. The check looks for signs of intended inheritance,
  /// not for actual derived classes.
  class ConcreteFinalCheck : public ClangTidyCheck
  {
  public:
    ConcreteFinalCheck(StringRef name, ClangTidyContext* context)
      : ClangTidyCheck{name, context}
      , _interfacePrefix{Options.get("InterfacePrefix", "I")}
      , _baseSuffix{Options.get("BaseSuffix", "Base")}
    {
    }

    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus11; }
    void storeOptions(ClangTidyOptions::OptionMap& options) override;

    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;

  private:
    StringRef const _interfacePrefix;
    StringRef const _baseSuffix;
  };
} // namespace clang::tidy::aobus
