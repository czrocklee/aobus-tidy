// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "MemberOrderCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang/AST/DeclCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/Specifiers.h>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  void MemberOrderCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(
      cxxRecordDecl(isDefinition(), unless(isExpansionInSystemHeader()), unless(isImplicit())).bind("record"), this);
  }

  void MemberOrderCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const* record = result.Nodes.getNodeAs<CXXRecordDecl>("record");

    if (record == nullptr)
    {
      return;
    }

    if (SourceLocation const loc = record->getLocation();
        loc.isInvalid() || loc.isMacroID() || sm.isInSystemHeader(loc))
    {
      return;
    }

    if (record->field_empty() && (record->method_begin() == record->method_end()) && record->getNumBases() == 0)
    {
      return;
    }

    AccessSpecifier previous = AS_none;

    for (auto const* decl : record->decls())
    {
      if (decl->isImplicit() || decl == record)
      {
        continue;
      }

      auto const* section = dyn_cast<AccessSpecDecl>(decl);

      // Default private access counts only if a member precedes the first label.
      if (previous == AS_none)
      {
        previous = record->isClass() && section == nullptr ? AS_private : AS_public;
      }

      if (section == nullptr || section->getLocation().isInvalid() || section->getLocation().isMacroID())
      {
        continue;
      }

      if (section->getAccess() < previous)
      {
        diag(section->getLocation(),
             "'%0' access section appears after '%1'; "
             "expected public before protected before private")
          << getAccessSpelling(section->getAccess()) << getAccessSpelling(previous);
        return;
      }

      previous = section->getAccess();
    }
  }
} // namespace clang::tidy::aobus
