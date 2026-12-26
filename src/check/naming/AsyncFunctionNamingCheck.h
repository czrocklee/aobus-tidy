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
#include <clang/Basic/LangOptions.h>
#include <llvm/ADT/SmallPtrSet.h>

#include <vector>

namespace clang::tidy::aobus
{
  class AsyncFunctionNamingCheck : public ClangTidyCheck
  {
  public:
    AsyncFunctionNamingCheck(StringRef name, ClangTidyContext* context);
    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus; }
    void storeOptions(ClangTidyOptions::OptionMap& options) override;
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;

  private:
    std::vector<StringRef> const _taskTypes;
    StringRef const _suffix;
    LookupIndex _lookupIndex;
    llvm::SmallPtrSet<FunctionDecl const*, 16> _diagnosedFunctions;
  };
} // namespace clang::tidy::aobus
