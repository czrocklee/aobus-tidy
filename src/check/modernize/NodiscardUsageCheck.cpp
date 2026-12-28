// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "NodiscardUsageCheck.h"

#include "analysis/QualifiedNames.h"
#include "analysis/RaiiHeuristics.h"
#include "analysis/SourceLocations.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Attr.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/AttrKinds.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/Specifiers.h>

#include <string>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    // An explicit instantiation has a location, but the template spells the attribute.
    bool isExplicitInstantiation(NamedDecl const& declaration)
    {
      auto kind = TSK_Undeclared;

      if (auto const* record = dyn_cast<CXXRecordDecl>(&declaration); record != nullptr)
      {
        kind = record->getTemplateSpecializationKind();
      }
      else if (auto const* function = dyn_cast<FunctionDecl>(&declaration); function != nullptr)
      {
        kind = function->getTemplateSpecializationKind();
      }

      return kind == TSK_ExplicitInstantiationDeclaration || kind == TSK_ExplicitInstantiationDefinition;
    }

    std::string written(WarnUnusedResultAttr const& attribute)
    {
      auto const name = attribute.getNormalizedFullName();
      return attribute.isGNUAttribute() ? "__attribute__((" + name + "))" : "[[" + name + "]]";
    }
  } // namespace

  NodiscardUsageCheck::NodiscardUsageCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _raii{Options}
    , _allowedNodiscardTypes{utils::options::parseStringList(Options.get("AllowedNodiscardTypes", ""))}
  {
  }

  void NodiscardUsageCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    _raii.storeOptions(Options, options);
    Options.store(options, "AllowedNodiscardTypes", utils::options::serializeStringList(_allowedNodiscardTypes));
  }

  void NodiscardUsageCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;
    auto const annotated = mapAnyOf(functionDecl, cxxRecordDecl).with(hasAttr(attr::WarnUnusedResult));
    finder->addMatcher(traverse(TK_IgnoreUnlessSpelledInSource, annotated.bind("decl")), this);

    if (_raii.hasConfiguredNames())
    {
      auto const unannotated = cxxRecordDecl(isDefinition(), unless(hasAttr(attr::WarnUnusedResult)));
      finder->addMatcher(traverse(TK_IgnoreUnlessSpelledInSource, unannotated.bind("decl")), this);
    }
  }

  void NodiscardUsageCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* decl = result.Nodes.getNodeAs<NamedDecl>("decl");
    auto const loc = decl->getLocation();

    if (!isUserFileLocation(loc, *result.SourceManager))
    {
      return;
    }

    auto const* attribute = decl->getAttr<WarnUnusedResultAttr>();

    if ((attribute != nullptr && (attribute->isInherited() || attribute->isImplicit())) ||
        isExplicitInstantiation(*decl))
    {
      return;
    }

    if (auto const* function = dyn_cast<FunctionDecl>(decl); function != nullptr)
    {
      // Discarding the object that a constructor creates releases its resource at once.
      if (auto const* constructor = dyn_cast<CXXConstructorDecl>(function);
          constructor != nullptr && _raii.isRaiiOwner(*constructor->getParent()))
      {
        return;
      }

      diag(loc, "remove %0 from function %1") << written(*attribute) << decl;
      return;
    }

    // Diagnose the written declaration, but use the complete class to assess ownership.
    auto const* record = cast<CXXRecordDecl>(decl)->getDefinition();

    if (record == nullptr)
    {
      return;
    }

    auto const* specialization = dyn_cast<ClassTemplateSpecializationDecl>(record);
    auto const name = specialization != nullptr ? specialization->getSpecializedTemplate()->getQualifiedNameAsString()
                                                : record->getQualifiedNameAsString();

    if (attribute != nullptr)
    {
      if (!containsQualifiedName(_allowedNodiscardTypes, name) && !_raii.isRaiiOwner(*record))
      {
        diag(loc, "remove %0 from non-RAII class %1") << written(*attribute) << record;
      }
    }
    else if (_raii.matchesConfiguredName(name) && _raii.isRaiiOwner(*record))
    {
      diag(loc, "add [[nodiscard]] to RAII class %0") << record;
    }
  }
} // namespace clang::tidy::aobus
