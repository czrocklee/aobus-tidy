// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "IdentifierNamingExtensionsCheck.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <llvm/ADT/STLExtras.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    bool hasConflictingAccess(FieldDecl const& field, bool isStruct)
    {
      return (field.getAccess() == AS_public) != isStruct;
    }

    StringRef fieldDiagnostic(FieldDecl const& field, bool isStruct, SourceManager const& sm)
    {
      auto const loc = field.getLocation();
      auto name = field.getName();

      if (loc.isMacroID() || sm.isInSystemHeader(loc) || name.empty())
      {
        return {};
      }

      if (hasConflictingAccess(field, isStruct))
      {
        return isStruct ? "nonstatic struct data members should be public; consider a class for "
                          "encapsulated state and review access labels"
                        : "nonstatic class data members should be private or protected; consider a struct "
                          "for public data and review access labels";
      }

      if (name == "_")
      {
        return {};
      }

      if (isStruct)
      {
        return name.starts_with('_') ? "struct data member '%0' should use camelCase without underscore prefix" : "";
      }

      if (!name.consume_front("_"))
      {
        return "class data member '%0' must use _camelCase (underscore prefix)";
      }

      return isLowercase(static_cast<unsigned char>(name.front())) && !name.contains('_')
               ? ""
               : "class data member '%0' should be _camelCase after the underscore";
    }

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4100)
#endif
    AST_MATCHER(CXXRecordDecl, hasFieldViolation)
    {
      auto const& sm = Finder->getASTContext().getSourceManager();
      return (Node.isClass() || Node.isStruct()) && !Node.isAnonymousStructOrUnion() &&
             llvm::any_of(Node.fields(),
                          [&](FieldDecl const* field)
                          { return !fieldDiagnostic(*field, Node.isStruct(), sm).empty(); });
    }
#ifdef _MSC_VER
#pragma warning(pop)
#endif
  } // namespace

  void IdentifierNamingExtensionsCheck::registerMatchers(MatchFinder* finder)
  {
    // An instantiated-ancestor query builds the TU-wide parent map. Only ask for records with a violation.
    finder->addMatcher(
      cxxRecordDecl(isDefinition(), hasFieldViolation(), unless(isInstantiated())).bind("record"), this);
  }

  void IdentifierNamingExtensionsCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const& record = *result.Nodes.getNodeAs<CXXRecordDecl>("record");

    bool reportedAccess = false;

    for (auto const* field : record.fields())
    {
      auto const message = fieldDiagnostic(*field, record.isStruct(), sm);

      if (message.empty())
      {
        continue;
      }

      if (!hasConflictingAccess(*field, record.isStruct()))
      {
        diag(field->getLocation(), message) << field->getName();
      }
      else if (!reportedAccess)
      {
        diag(field->getLocation(), message);
        reportedAccess = true;
      }
    }
  }
} // namespace clang::tidy::aobus
