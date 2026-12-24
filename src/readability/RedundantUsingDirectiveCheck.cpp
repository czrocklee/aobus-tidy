// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "RedundantUsingDirectiveCheck.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/SourceLocation.h>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  void RedundantUsingDirectiveCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(usingDirectiveDecl().bind("using"), this);
  }

  void RedundantUsingDirectiveCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* usingDecl = result.Nodes.getNodeAs<UsingDirectiveDecl>("using");

    if (usingDecl == nullptr)
    {
      return;
    }

    SourceLocation const loc = usingDecl->getBeginLoc();

    if (loc.isInvalid() || loc.isMacroID() || result.SourceManager->isInSystemHeader(loc))
    {
      return;
    }

    if (auto const* nominated = usingDecl->getNominatedNamespace();
        nominated != nullptr && nominated->Encloses(usingDecl->getDeclContext()))
    {
      diag(loc, "redundant 'using namespace %0' declaration inside its own namespace") << nominated->getNameAsString();
    }
  }
} // namespace clang::tidy::aobus
