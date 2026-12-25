// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "IdentifierNamingExtensionsCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/Specifiers.h>
#include <llvm/ADT/StringRef.h>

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

  void IdentifierNamingExtensionsCheck::onEndOfTranslationUnit()
  {
    _hasPrivateMembers.clear();
  }

  bool IdentifierNamingExtensionsCheck::hasPrivateMembers(CXXRecordDecl const& record)
  {
    auto const [it, inserted] = _hasPrivateMembers.try_emplace(&record, false);

    if (inserted)
    {
      it->second =
        std::ranges::any_of(record.fields(), [](FieldDecl const* field) { return field->getAccess() == AS_private; });
    }

    return it->second;
  }

  void IdentifierNamingExtensionsCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(
      fieldDecl(hasDeclContext(cxxRecordDecl(isDefinition()).bind("record")), unless(isInstantiated())).bind("field"),
      this);
  }

  void IdentifierNamingExtensionsCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const* field = result.Nodes.getNodeAs<FieldDecl>("field");
    auto const* record = result.Nodes.getNodeAs<CXXRecordDecl>("record");

    if ((field == nullptr) || (record == nullptr))
    {
      return;
    }

    if (sm.isInSystemHeader(field->getLocation()) || field->getLocation().isMacroID())
    {
      return;
    }

    StringRef const name = field->getName();

    if (name.empty() || name == "_")
    {
      return;
    }

    StringRef const prefixLabel = _classMemberPrefix == "_" ? "underscore" : _classMemberPrefix;

    if (record->isClass())
    {
      if (!name.starts_with(_classMemberPrefix))
      {
        diag(field->getLocation(), "class data member '%0' must use %1camelCase (%2 prefix)")
          << name << _classMemberPrefix << prefixLabel;
      }
      else if (!isCamelBack(name.drop_front(_classMemberPrefix.size())))
      {
        diag(field->getLocation(), "class data member '%0' should be %1camelCase%2")
          << name << _classMemberPrefix << (_classMemberPrefix == "_" ? " after the underscore" : "");
      }
    }
    else if (record->isStruct() && !_classMemberPrefix.empty() && name.starts_with(_classMemberPrefix) &&
             !record->isAnonymousStructOrUnion() && !hasPrivateMembers(*record))
    {
      diag(field->getLocation(), "struct data member '%0' should use camelCase without %1 prefix")
        << name << prefixLabel;
    }
  }
} // namespace clang::tidy::aobus
