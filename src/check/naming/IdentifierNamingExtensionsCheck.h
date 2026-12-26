// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>

namespace clang::tidy::aobus
{
  /// Classes require the member prefix. Structs with private fields may use it;
  /// structs without private fields must omit it.
  class IdentifierNamingExtensionsCheck : public ClangTidyCheck
  {
  public:
    IdentifierNamingExtensionsCheck(StringRef name, ClangTidyContext* context);
    void storeOptions(ClangTidyOptions::OptionMap& options) override;
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;

  private:
    StringRef const _classMemberPrefix;
  };
} // namespace clang::tidy::aobus
