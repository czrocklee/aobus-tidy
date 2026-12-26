// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "RedundantUsingDirectiveCheck.h"

#include "analysis/SourceLocations.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallPtrSet.h>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    // Whether the namespace has a directive for one that shares a deeper enclosing namespace with the context.
    // Names from there appear in that deeper namespace only because of the directive in the context.
    bool canReachDeeperNames(NamespaceDecl const& from,
                             NamespaceDecl const& nominated,
                             DeclContext const& context,
                             llvm::SmallPtrSetImpl<NamespaceDecl const*>& visited)
    {
      return visited.insert(from.getCanonicalDecl()).second &&
             llvm::any_of(from.using_directives(),
                          [&](UsingDirectiveDecl const* directive)
                          {
                            auto const& next = *directive->getNominatedNamespace();

                            for (auto const* outer = context.getEnclosingNamespaceContext(); !outer->Equals(&nominated);
                                 outer = outer->getParent()->getEnclosingNamespaceContext())
                            {
                              if (outer->Encloses(&next) && !next.Encloses(&context))
                              {
                                return true;
                              }
                            }

                            return canReachDeeperNames(next, nominated, context, visited);
                          });
    }

    bool canReachDeeperNames(NamespaceDecl const& nominated, DeclContext const& context)
    {
      auto visited = llvm::SmallPtrSet<NamespaceDecl const*, 4>{};
      return canReachDeeperNames(nominated, nominated, context, visited);
    }

    bool isRedundant(NamespaceDecl const& nominated, DeclContext const* context)
    {
      auto const& scope = *context;

      if (context->isFunctionOrMethod())
      {
        return nominated.Encloses(context) && !canReachDeeperNames(nominated, scope);
      }

      // In a nested namespace, qualified lookup such as outer::nested::Name
      // follows the directive. No qualified name reaches an unnamed namespace.
      while (!context->isFileContext() ||
             (isa<NamespaceDecl>(context) && cast<NamespaceDecl>(context)->isAnonymousNamespace()))
      {
        context = context->getParent();
      }

      return nominated.Equals(context) && !canReachDeeperNames(nominated, scope);
    }
  } // namespace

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

    if (!isUserFileLocation(loc, *result.SourceManager))
    {
      return;
    }

    if (auto const* nominated = usingDecl->getNominatedNamespace();
        nominated != nullptr && isRedundant(*nominated, usingDecl->getDeclContext()))
    {
      diag(loc, "redundant 'using namespace %0' declaration inside its own namespace") << nominated->getNameAsString();
    }
  }
} // namespace clang::tidy::aobus
