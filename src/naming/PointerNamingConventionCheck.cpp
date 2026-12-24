// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "PointerNamingConventionCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/Decl.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>

#include <algorithm>
#include <cctype>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  PointerNamingConventionCheck::PointerNamingConventionCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _managedPointerTypes{
        utils::options::parseStringList(Options.get("ManagedPointerTypes", "::std::shared_ptr;::std::unique_ptr;::std::weak_ptr")),
      }
    , _hungarianPrefixes{utils::options::parseStringList(Options.get("HungarianPrefixes", "p;_p"))}
    , _managedPointerSuffix{Options.get("ManagedPointerSuffix", "Ptr")}
  {
  }

  void PointerNamingConventionCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "ManagedPointerTypes", utils::options::serializeStringList(_managedPointerTypes));
    Options.store(options, "HungarianPrefixes", utils::options::serializeStringList(_hungarianPrefixes));
    Options.store(options, "ManagedPointerSuffix", _managedPointerSuffix);
  }

  void PointerNamingConventionCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    if (_hungarianPrefixes.empty() && _managedPointerSuffix.empty())
    {
      return;
    }

    if (!_managedPointerTypes.empty())
    {
      auto const managedPointerRecord = recordType(hasDeclaration(cxxRecordDecl(hasAnyName(_managedPointerTypes))));
      auto const managed = qualType(hasUnqualifiedDesugaredType(managedPointerRecord));
      finder->addMatcher(declaratorDecl(hasType(qualType(anyOf(managed, references(managed))))).bind("managed"), this);
    }

    auto const raw = qualType(hasUnqualifiedDesugaredType(pointerType()));
    finder->addMatcher(declaratorDecl(hasType(qualType(anyOf(raw, references(raw))))).bind("raw"), this);
  }

  void PointerNamingConventionCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* managed = result.Nodes.getNodeAs<DeclaratorDecl>("managed");
    auto const* decl = managed != nullptr ? managed : result.Nodes.getNodeAs<DeclaratorDecl>("raw");

    if (decl == nullptr || decl->getIdentifier() == nullptr || decl->getName().empty())
    {
      return;
    }

    auto const name = decl->getName();
    auto const prefix =
      std::ranges::find_if(_hungarianPrefixes,
                           [name](StringRef candidate)
                           {
                             return name.starts_with(candidate) && name.size() > candidate.size() &&
                                    std::isupper(static_cast<unsigned char>(name[candidate.size()])) != 0;
                           });
    bool const wrongSuffix =
      !_managedPointerSuffix.empty() && name.ends_with(_managedPointerSuffix) != (managed != nullptr);

    if ((prefix == _hungarianPrefixes.end() && !wrongSuffix) ||
        !ast_matchers::match(ast_matchers::isInstantiated(), *decl, *result.Context).empty())
    {
      return;
    }

    if (prefix != _hungarianPrefixes.end())
    {
      diag(decl->getLocation(), "pointer variable '%0' must not use Hungarian notation ('%1' prefix)")
        << name << *prefix;
    }

    if (wrongSuffix && managed != nullptr)
    {
      diag(decl->getLocation(), "managed pointer variable '%0' should end with '%1'") << name << _managedPointerSuffix;
    }
    else if (wrongSuffix)
    {
      diag(decl->getLocation(), "raw pointer variable '%0' must not use the '%1' suffix reserved for managed pointers")
        << name << _managedPointerSuffix;
    }
  }
} // namespace clang::tidy::aobus
