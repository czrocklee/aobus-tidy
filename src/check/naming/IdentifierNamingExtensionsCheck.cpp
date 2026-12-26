// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "IdentifierNamingExtensionsCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>

#include <algorithm>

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

  IdentifierNamingExtensionsCheck::IdentifierNamingExtensionsCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}, _classMemberPrefix{Options.get("ClassMemberPrefix", "_")}
  {
  }

  void IdentifierNamingExtensionsCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "ClassMemberPrefix", _classMemberPrefix);
  }

  void IdentifierNamingExtensionsCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(cxxRecordDecl(isDefinition(), unless(isInstantiated())).bind("record"), this);
  }

  void IdentifierNamingExtensionsCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const& record = *result.Nodes.getNodeAs<CXXRecordDecl>("record");

    if (!record.isClass() && !record.isStruct())
    {
      return;
    }

    // Unlike hasPrivateFields(), count unnamed private bit-fields too.
    if (record.isStruct() &&
        (record.isAnonymousStructOrUnion() || _classMemberPrefix.empty() ||
         std::ranges::any_of(record.fields(), [](FieldDecl const* field) { return field->getAccess() == AS_private; })))
    {
      return;
    }

    StringRef const prefixLabel = _classMemberPrefix == "_" ? "underscore" : _classMemberPrefix;

    for (auto const* field : record.fields())
    {
      auto const loc = field->getLocation();
      auto const name = field->getName();

      if (loc.isMacroID() || sm.isInSystemHeader(loc) || name.empty() || name == "_")
      {
        continue;
      }

      if (record.isStruct())
      {
        if (name.starts_with(_classMemberPrefix))
        {
          diag(loc, "struct data member '%0' should use camelCase without %1 prefix") << name << prefixLabel;
        }
      }
      else if (!name.starts_with(_classMemberPrefix))
      {
        diag(loc, "class data member '%0' must use %1camelCase (%2 prefix)")
          << name << _classMemberPrefix << prefixLabel;
      }
      else if (!isCamelBack(name.drop_front(_classMemberPrefix.size())))
      {
        diag(loc, "class data member '%0' should be %1camelCase%2")
          << name << _classMemberPrefix << (_classMemberPrefix == "_" ? " after the underscore" : "");
      }
    }
  }
} // namespace clang::tidy::aobus
