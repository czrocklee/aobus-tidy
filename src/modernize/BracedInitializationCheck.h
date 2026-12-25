// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceLocation.h>

#include <string>
#include <vector>

namespace clang::tidy::aobus
{
  class BracedInitializationCheck : public ClangTidyCheck
  {
  public:
    BracedInitializationCheck(StringRef name, ClangTidyContext* context)
      : ClangTidyCheck{name, context}
    {
    }

    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus11; }
    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

    struct BraceTarget final
    {
      DynTypedNode node;
      // Clang cannot analyze the braces before it knows the template arguments.
      bool isDependent = false;
      SourceLocation lParen;
      SourceLocation rParen;
      std::string name;
    };

  private:
    ASTContext* _context = nullptr;
    std::vector<BraceTarget> _targets;
    // The initializers of constructors in templates. One of them can show that braces would not work.
    std::vector<BraceTarget> _instantiations;
  };
} // namespace clang::tidy::aobus
