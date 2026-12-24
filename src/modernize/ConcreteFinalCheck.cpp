// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ConcreteFinalCheck.h"

#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/Specifiers.h>

#include <algorithm>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    bool isSafeConcreteCandidate(CXXRecordDecl const* record, StringRef interfacePrefix, StringRef baseSuffix)
    {
      if (record->isPolymorphic() || record->getNumBases() > 0)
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
  } // namespace

  void ConcreteFinalCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "InterfacePrefix", _interfacePrefix);
    Options.store(options, "BaseSuffix", _baseSuffix);
  }

  void ConcreteFinalCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(
      cxxRecordDecl(isDefinition(), unless(isFinal()), unless(isExpansionInSystemHeader())).bind("record"), this);
  }

  void ConcreteFinalCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const* record = result.Nodes.getNodeAs<CXXRecordDecl>("record");

    if (record == nullptr)
    {
      return;
    }

    SourceLocation const loc = record->getLocation();

    if (loc.isInvalid() || loc.isMacroID() || sm.isInSystemHeader(loc))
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

    if (!isSafeConcreteCandidate(record, _interfacePrefix, _baseSuffix))
    {
      return;
    }

    diag(loc, "concrete %0 '%1' should be marked 'final'") << (record->isClass() ? "class" : "struct") << record;
  }
} // namespace clang::tidy::aobus
