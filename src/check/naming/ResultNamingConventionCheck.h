// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include "analysis/LookupIndex.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/SmallVector.h>

#include <vector>

namespace clang::tidy::aobus
{
  class ResultNamingConventionCheck : public ClangTidyCheck
  {
  public:
    ResultNamingConventionCheck(StringRef name, ClangTidyContext* context);
    bool isLanguageVersionSupported(LangOptions const& lang) const override { return lang.CPlusPlus; }
    void storeOptions(ClangTidyOptions::OptionMap& options) override;

    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    StringRef resultType(QualType type) const;
    bool hasResultInitializerContract(Expr const& source, Expr const& instantiated);
    void diagnoseDeclaration(ValueDecl const& declaration, StringRef typeName);

    std::vector<StringRef> const _resultTypes;
    StringRef const _shortName;
    StringRef const _suffix;
    StringRef const _memberPrefix;

    LookupIndex _lookupIndex;
    llvm::DenseMap<unsigned, VarDecl const*> _sourceAutoVariables;
    llvm::SmallVector<VarDecl const*> _instantiatedAutoVariables;
    llvm::DenseSet<unsigned> _diagnosedLocations;
  };
} // namespace clang::tidy::aobus
