// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "analysis/LookupIndex.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/Decl.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/MapVector.h>

namespace clang::tidy::aobus
{
  /// Checks std::optional binding names and distinguishes boolean contexts
  /// from uses that materialize a bool.
  class OptionalNamingAndUsageCheck : public ClangTidyCheck
  {
  public:
    OptionalNamingAndUsageCheck(StringRef name, ClangTidyContext* context);
    void storeOptions(ClangTidyOptions::OptionMap& options) override;
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    void checkName(DeclaratorDecl const& decl);
    void suggestConversion(SourceLocation loc);

    // How the expansions of a macro use a has_value() call in its argument.
    struct MacroUse final
    {
      bool hasBooleanContext = false;
      bool needsBool = false;
    };
    llvm::MapVector<SourceLocation, MacroUse> _macroArguments;
    StringRef _optionalPrefix;
    StringRef _ignoredPrefix;
    LookupIndex _lookupIndex;
  };
} // namespace clang::tidy::aobus
