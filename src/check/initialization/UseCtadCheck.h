// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>

#include <vector>

namespace clang
{
  class ASTContext;
  class Expr;
  class TemplateDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  class UseCtadCheck : public ClangTidyCheck
  {
  public:
    UseCtadCheck(StringRef name, ClangTidyContext* context);
    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus17; }
    void storeOptions(ClangTidyOptions::OptionMap& options) override;

    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    struct Candidate final
    {
      DynTypedNode node;
      SourceLocation location;
      TemplateDecl const* templateName = nullptr;
    };

    void checkDeduced(TypeSourceInfo const* typeInfo,
                      QualType type,
                      SourceLocation loc,
                      Expr const* init,
                      SourceManager const& sm,
                      bool isAllocation = false);
    void checkExplicit(TypeSourceInfo const* typeInfo,
                       SourceLocation loc,
                       Expr const* init,
                       DynTypedNode const& node,
                       ASTContext& context);

    std::vector<StringRef> const _ignoredTemplates;
    std::vector<Candidate> _candidates;
  };
} // namespace clang::tidy::aobus
