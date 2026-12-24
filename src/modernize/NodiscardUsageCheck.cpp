// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "NodiscardUsageCheck.h"

#include "support/RaiiHeuristics.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/Attr.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/AttrKinds.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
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
    finder->addMatcher(functionDecl(hasAttr(attr::WarnUnusedResult)).bind("decl"), this);

    if (_raii.hasConfiguredNames())
    {
      finder->addMatcher(cxxRecordDecl(isDefinition()).bind("decl"), this);
    }
    else
    {
      finder->addMatcher(cxxRecordDecl(isDefinition(), hasAttr(attr::WarnUnusedResult)).bind("decl"), this);
    }
  }

  void NodiscardUsageCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* decl = result.Nodes.getNodeAs<NamedDecl>("decl");
    auto const loc = decl->getLocation();

    if (loc.isInvalid() || loc.isMacroID() || result.SourceManager->isInSystemHeader(loc))
    {
      return;
    }

    if (isa<FunctionDecl>(decl))
    {
      diag(loc, "remove [[nodiscard]] from function %0") << decl;
      return;
    }

    // The configured names require the attribute only on owners. Other owners may still opt in.
    auto const* record = cast<CXXRecordDecl>(decl);
    auto const* specialization = dyn_cast<ClassTemplateSpecializationDecl>(record);
    auto const name = specialization != nullptr ? specialization->getSpecializedTemplate()->getQualifiedNameAsString()
                                                : record->getQualifiedNameAsString();

    if (record->hasAttr<WarnUnusedResultAttr>())
    {
      if (!containsQualifiedName(_allowedNodiscardTypes, name) && !_raii.isRaiiOwner(*record))
      {
        diag(loc, "remove [[nodiscard]] from non-RAII class %0") << record;
      }
    }
    else if (_raii.matchesConfiguredName(name) && _raii.isRaiiOwner(*record))
    {
      diag(loc, "add [[nodiscard]] to RAII class %0") << record;
    }
  }
} // namespace clang::tidy::aobus
