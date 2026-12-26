// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "IdentifierNamingExtensionsCheck.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    bool isCamelBack(StringRef name)
    {
      return !name.empty() && isLowercase(static_cast<unsigned char>(name[0])) && !name.contains('_');
    }
  } // namespace

  void IdentifierNamingExtensionsCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(cxxRecordDecl(isDefinition(), unless(isInstantiated())).bind("record"), this);
  }

  void IdentifierNamingExtensionsCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const& record = *result.Nodes.getNodeAs<CXXRecordDecl>("record");

    if ((!record.isClass() && !record.isStruct()) || record.isAnonymousStructOrUnion())
    {
      return;
    }

    bool reportedAccess = false;

    for (auto const* field : record.fields())
    {
      auto const loc = field->getLocation();
      auto const name = field->getName();

      if (loc.isMacroID() || sm.isInSystemHeader(loc) || name.empty())
      {
        continue;
      }

      // The choice of record kind affects the spelling of every conflicting field.
      if (bool const isPublic = field->getAccess() == AS_public; isPublic != record.isStruct())
      {
        if (!reportedAccess)
        {
          diag(loc,
               record.isStruct() ? "nonstatic struct data members should be public; consider a class for "
                                   "encapsulated state and review access labels"
                                 : "nonstatic class data members should be private or protected; consider a struct "
                                   "for public data and review access labels");
          reportedAccess = true;
        }

        continue;
      }

      if (name == "_")
      {
        continue;
      }

      if (record.isStruct())
      {
        if (name.starts_with('_'))
        {
          diag(loc, "struct data member '%0' should use camelCase without underscore prefix") << name;
        }
      }
      else if (!name.starts_with('_'))
      {
        diag(loc, "class data member '%0' must use _camelCase (underscore prefix)") << name;
      }
      else if (!isCamelBack(name.drop_front()))
      {
        diag(loc, "class data member '%0' should be _camelCase after the underscore") << name;
      }
    }
  }
} // namespace clang::tidy::aobus
