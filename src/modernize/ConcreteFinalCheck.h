// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/SmallVector.h>

namespace clang
{
  class CXXRecordDecl;
  class ConceptSpecializationExpr;
  class Decl;
  class DeclContext;
  class IdentifierInfo;
  class QualType;
  class TemplateArgument;
  class TemplateDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Suggests `final` for private nested records and records declared directly in
  /// anonymous namespaces. It skips base classes in this translation unit, signs
  /// of intended inheritance and empty classes.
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
    void onEndOfTranslationUnit() override;

  private:
    void exempt(QualType type);
    void exemptConstrained(TemplateDecl const& declaration, ArrayRef<TemplateArgument> arguments);
    void exemptArguments(ArrayRef<TemplateArgument> arguments);
    void collectBases(CXXRecordDecl const& record);
    void collectNestedBases(DeclContext const& context);

    llvm::SmallVector<CXXRecordDecl const*> _candidates;
    llvm::DenseSet<Decl const*> _bases;
    // The last names of base classes such as Outer<T>::Inner.
    llvm::DenseSet<IdentifierInfo const*> _dependentNames;
    llvm::SmallVector<ConceptSpecializationExpr const*> _constraints;
    // Whether a template asks if its parameter is final.
    bool _hasDependentQuery = false;
    StringRef const _interfacePrefix;
    StringRef const _baseSuffix;
  };
} // namespace clang::tidy::aobus
