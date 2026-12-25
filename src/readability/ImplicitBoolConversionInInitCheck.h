// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "support/LookupIndex.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>

namespace clang::tidy::aobus
{
  /// Finds implicit boolean conversions in if statements with an initialization statement
  /// where the condition is just the initialized variable.
  ///
  /// For example:
  /// \code
  ///   if (auto ptr = raw(); ptr) {} // triggers a warning to use '!= nullptr'
  /// \endcode
  class ImplicitBoolConversionInInitCheck : public ClangTidyCheck
  {
  public:
    ImplicitBoolConversionInInitCheck(StringRef name, ClangTidyContext* context);
    bool isLanguageVersionSupported(LangOptions const& langOpts) const override { return langOpts.CPlusPlus17; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;

  private:
    LookupIndex _lookupIndex;
  };
} // namespace clang::tidy::aobus
