// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "LookupIndex.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclFriend.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/DeclarationName.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLExtras.h>

namespace clang::tidy::aobus
{
  DeclContextLookupResult lookupInStd(DeclarationName name, ASTContext const& context)
  {
    auto const identifier = context.Idents.find("std");

    if (identifier == context.Idents.end())
    {
      return {};
    }

    auto const* space = context.getTranslationUnitDecl()->lookup(identifier->second).find_first<NamespaceDecl>();
    return space != nullptr ? space->lookup(name) : DeclContextLookupResult{};
  }

  bool LookupIndex::hasNamespaceMember(ASTContext const& context, DeclarationName name, Predicate predicate)
  {
    fill(context);
    return llvm::any_of(
      _namespaces,
      [&](DeclContext const* space)
      { return llvm::any_of(space->lookup(name), [&](NamedDecl const* found) { return predicate(*found); }); });
  }

  bool LookupIndex::hasMatch(Functions const& functions, DeclarationName name, Predicate predicate)
  {
    auto const found = functions.find(name);
    return found != functions.end() &&
           llvm::any_of(found->second, [&](NamedDecl const* function) { return predicate(*function); });
  }

  bool LookupIndex::hasTemplateFriend(ASTContext const& context, DeclarationName name, Predicate predicate)
  {
    fill(context);
    return hasMatch(_templateFriends, name, predicate);
  }

  bool LookupIndex::hasMemberOperator(ASTContext const& context, DeclarationName name, Predicate predicate)
  {
    fill(context);
    return hasMatch(_memberOperators, name, predicate);
  }

  void LookupIndex::fill(ASTContext const& context)
  {
    if (_namespaces.empty())
    {
      auto const* unit = context.getTranslationUnitDecl();
      _namespaces.insert(unit);
      addScope(*unit);
    }
  }

  void LookupIndex::addScope(DeclContext const& scope)
  {
    for (auto const* declaration : scope.decls())
    {
      if (auto const* space = dyn_cast<NamespaceDecl>(declaration); space != nullptr)
      {
        if (!space->isStdNamespace())
        {
          _namespaces.insert(space->getPrimaryContext());
          addScope(*space);
        }
      }
      else if (isa<LinkageSpecDecl, ExportDecl>(declaration))
      {
        addScope(*cast<DeclContext>(declaration));
      }
      else
      {
        addClass(*declaration);
      }
    }
  }

  void LookupIndex::addClass(Decl const& declaration)
  {
    auto const* pattern = dyn_cast<ClassTemplateDecl>(&declaration);
    auto const* record = pattern != nullptr ? pattern->getTemplatedDecl() : dyn_cast<CXXRecordDecl>(&declaration);

    if (record == nullptr || !record->isThisDeclarationADefinition())
    {
      return;
    }

    for (auto const* member : record->decls())
    {
      if (auto const* friendship = dyn_cast<FriendDecl>(member); friendship != nullptr)
      {
        // Otherwise the enclosing namespace provides the friend.
        if (auto const* function = friendship->getFriendDecl(); function != nullptr && record->isDependentContext())
        {
          _templateFriends[function->getDeclName()].push_back(function);
        }
      }
      else if (auto const* function = member->getAsFunction(); function != nullptr)
      {
        if (function->isOverloadedOperator())
        {
          _memberOperators[function->getDeclName()].push_back(function);
        }
      }
      else
      {
        addClass(*member);
      }
    }
  }
} // namespace clang::tidy::aobus
