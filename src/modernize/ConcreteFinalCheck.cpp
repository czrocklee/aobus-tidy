// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ConcreteFinalCheck.h"

#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/ExprConcepts.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/TemplateName.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <clang/Basic/TypeTraits.h>
#include <llvm/ADT/STLExtras.h>

#include <algorithm>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    bool isSafeConcreteCandidate(CXXRecordDecl const* record, StringRef interfacePrefix, StringRef baseSuffix)
    {
      // A template such as std::unique_ptr can store an empty class in no space, unless it is final.
      if (record->isUnion() || record->isPolymorphic() || record->getNumBases() > 0 || record->isEmpty())
      {
        return false;
      }

      auto const* id = record->getIdentifier();

      if (id == nullptr)
      {
        return false;
      }

      StringRef const name = id->getName();

      // The uppercase test lets the default prefix exempt IWorker but not Item.
      if (!interfacePrefix.empty() && name.starts_with(interfacePrefix) && name.size() > interfacePrefix.size() &&
          isUppercase(static_cast<unsigned char>(name[interfacePrefix.size()])))
      {
        return false;
      }

      if (!baseSuffix.empty() && name.ends_with(baseSuffix))
      {
        return false;
      }

      // Protected construction or destruction suggests the class is meant to be a base.
      if (std::ranges::any_of(record->ctors(), [](auto const* ctor) { return ctor->getAccess() == AS_protected; }))
      {
        return false;
      }

      if (auto const* dtor = record->getDestructor(); dtor != nullptr && dtor->getAccess() == AS_protected)
      {
        return false;
      }

      if (record->getTemplateSpecializationKind() != TSK_Undeclared)
      {
        return false;
      }

      return true;
    }

    // Instantiations share the class that the source declares.
    Decl const* sourceDeclaration(CXXRecordDecl const& record)
    {
      auto const* pattern = record.getTemplateInstantiationPattern();
      return (pattern != nullptr ? pattern : &record)->getCanonicalDecl();
    }
  } // namespace

  void ConcreteFinalCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "InterfacePrefix", _interfacePrefix);
    Options.store(options, "BaseSuffix", _baseSuffix);
  }

  void ConcreteFinalCheck::registerMatchers(MatchFinder* finder)
  {
    // NOLINTNEXTLINE(misc-include-cleaner) -- ASTMatchers.h declares its own matchers this way.
    static ast_matchers::internal::VariadicDynCastAllOfMatcher<Stmt, TypeTraitExpr> const kTypeTraitExpr;
    // NOLINTNEXTLINE(misc-include-cleaner) -- ASTMatchers.h declares its own matchers this way.
    static ast_matchers::internal::VariadicDynCastAllOfMatcher<Stmt, ConceptSpecializationExpr> const kConstraintExpr;
    finder->addMatcher(cxxRecordDecl(isDefinition()).bind("record"), this);
    finder->addMatcher(kTypeTraitExpr().bind("trait"), this);
    finder->addMatcher(kConstraintExpr().bind("constraint"), this);
  }

  void ConcreteFinalCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;

    if (auto const* trait = result.Nodes.getNodeAs<TypeTraitExpr>("trait"); trait != nullptr)
    {
      if (trait->getTrait() == UTT_IsFinal)
      {
        auto const type = trait->getArg(0)->getType();
        _hasDependentQuery |= type->isDependentType();
        exempt(type);
      }

      return;
    }

    if (auto const* constraint = result.Nodes.getNodeAs<ConceptSpecializationExpr>("constraint"); constraint != nullptr)
    {
      _constraints.push_back(constraint);
      return;
    }

    auto const* record = result.Nodes.getNodeAs<CXXRecordDecl>("record");

    if (record == nullptr)
    {
      return;
    }

    collectBases(*record);
    SourceLocation const loc = record->getLocation();

    if (loc.isInvalid() || loc.isMacroID() || sm.isInSystemHeader(loc) || record->isEffectivelyFinal())
    {
      return;
    }

    auto const* dc = record->getDeclContext();
    auto const* ns = dyn_cast<NamespaceDecl>(dc);
    bool const inAnonymousNamespace = ns != nullptr && ns->isAnonymousNamespace();
    bool const isPrivateNested = isa<CXXRecordDecl>(dc) && record->getAccess() == AS_private;

    if (!inAnonymousNamespace && !isPrivateNested)
    {
      return;
    }

    if (isSafeConcreteCandidate(record, _interfacePrefix, _baseSuffix))
    {
      _candidates.push_back(record);
    }
  }

  void ConcreteFinalCheck::collectBases(CXXRecordDecl const& record)
  {
    for (auto const& base : record.bases())
    {
      exempt(base.getType());
    }
  }

  void ConcreteFinalCheck::exempt(QualType type)
  {
    type = type.getCanonicalType();

    if (auto const* record = type->getAsCXXRecordDecl(); record != nullptr)
    {
      _bases.insert(sourceDeclaration(*record));
    }
    else if (auto const* specialization = type->getAs<TemplateSpecializationType>(); specialization != nullptr)
    {
      auto const* declaration =
        dyn_cast_or_null<ClassTemplateDecl>(specialization->getTemplateName().getAsTemplateDecl());

      if (declaration != nullptr)
      {
        _bases.insert(declaration->getTemplatedDecl()->getCanonicalDecl());
      }
      else if (auto const* dependent = specialization->getTemplateName().getAsDependentTemplateName();
               dependent != nullptr)
      {
        _dependentNames.insert(dependent->getName().getIdentifier());
      }
    }
    else if (auto const* dependent = type->getAs<DependentNameType>(); dependent != nullptr)
    {
      _dependentNames.insert(dependent->getIdentifier());
    }
  }

  // A constraint does not tell which types it was checked with. No library asks for a concept of the project.
  void ConcreteFinalCheck::exemptConstrained(TemplateDecl const& declaration, ArrayRef<TemplateArgument> arguments)
  {
    if (_hasDependentQuery &&
        !declaration.getASTContext().getSourceManager().isInSystemHeader(declaration.getLocation()))
    {
      exemptArguments(arguments);
    }
  }

  void ConcreteFinalCheck::exemptArguments(ArrayRef<TemplateArgument> arguments)
  {
    for (auto const& argument : arguments)
    {
      if (argument.getKind() == TemplateArgument::Type)
      {
        exempt(argument.getAsType());
      }
      else if (argument.getKind() == TemplateArgument::Pack)
      {
        exemptArguments(argument.pack_elements());
      }
    }
  }

  // The matchers do not visit system headers, but a standard container can derive from its allocator.
  void ConcreteFinalCheck::collectNestedBases(DeclContext const& context)
  {
    for (auto const* declaration : context.decls())
    {
      if (auto const* classTemplate = dyn_cast<ClassTemplateDecl>(declaration); classTemplate != nullptr)
      {
        bool const isQuery = classTemplate->isInStdNamespace() && classTemplate->getName() == "is_final";

        for (auto const* specialization : classTemplate->specializations())
        {
          exemptConstrained(*classTemplate, specialization->getTemplateArgs().asArray());

          if (isQuery)
          {
            exempt(specialization->getTemplateArgs()[0].getAsType());
          }
          else if (specialization->isThisDeclarationADefinition())
          {
            collectBases(*specialization);
            collectNestedBases(*specialization);
          }
        }
      }
      else if (auto const* variable = dyn_cast<VarTemplateDecl>(declaration); variable != nullptr)
      {
        if (variable->isInStdNamespace() && variable->getName() == "is_final_v")
        {
          for (auto const* specialization : variable->specializations())
          {
            exempt(specialization->getTemplateArgs()[0].getAsType());
          }
        }
      }
      else if (auto const* functionTemplate = dyn_cast<FunctionTemplateDecl>(declaration); functionTemplate != nullptr)
      {
        for (auto const* specialization : functionTemplate->specializations())
        {
          exemptConstrained(*functionTemplate, specialization->getTemplateSpecializationArgs()->asArray());
          collectNestedBases(*specialization);
        }
      }
      else if (isa<NamespaceDecl, LinkageSpecDecl, CXXRecordDecl, FunctionDecl>(declaration))
      {
        if (auto const* record = dyn_cast<CXXRecordDecl>(declaration);
            record != nullptr && record->isThisDeclarationADefinition())
        {
          collectBases(*record);
        }

        collectNestedBases(*cast<DeclContext>(declaration));
      }
    }
  }

  void ConcreteFinalCheck::onEndOfTranslationUnit()
  {
    if (!_candidates.empty())
    {
      llvm::for_each(_constraints,
                     [this](ConceptSpecializationExpr const* constraint)
                     { exemptConstrained(*constraint->getNamedConcept(), constraint->getTemplateArguments()); });
      collectNestedBases(*_candidates.front()->getASTContext().getTranslationUnitDecl());
    }

    for (auto const* record : _candidates)
    {
      if (!_bases.contains(sourceDeclaration(*record)) && !_dependentNames.contains(record->getIdentifier()))
      {
        diag(record->getLocation(), "concrete %0 %1 should be marked 'final'")
          << (record->isClass() ? "class" : "struct") << record;
      }
    }

    _candidates.clear();
    _bases.clear();
    _dependentNames.clear();
    _constraints.clear();
    _hasDependentQuery = false;
  }
} // namespace clang::tidy::aobus
