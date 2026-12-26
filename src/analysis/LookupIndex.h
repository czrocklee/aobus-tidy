// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclarationName.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/ADT/SetVector.h>
#include <llvm/ADT/SmallVector.h>

namespace clang::tidy::aobus
{
  // Query individual names in std without indexing its classes and nested namespaces.
  DeclContextLookupResult lookupInStd(DeclarationName name, ASTContext const& context);

  // Finds the functions that argument-dependent lookup, a using directive or an instantiation could bring in. It
  // ignores namespace std. An index serves one translation unit and is filled when it is first used.
  class LookupIndex final
  {
  public:
    using Predicate = llvm::function_ref<bool(NamedDecl const&)>;

    // Whether a namespace, the global one or a friend declaration has a matching declaration.
    bool hasNamespaceMember(ASTContext const& context, DeclarationName name, Predicate predicate);
    // Whether a class template befriends a matching function, which only its specializations make visible.
    bool hasTemplateFriend(ASTContext const& context, DeclarationName name, Predicate predicate);
    // Whether a class has a matching operator.
    bool hasMemberOperator(ASTContext const& context, DeclarationName name, Predicate predicate);

  private:
    using Functions = llvm::DenseMap<DeclarationName, llvm::SmallVector<NamedDecl const*, 1>>;

    static bool hasMatch(Functions const& functions, DeclarationName name, Predicate predicate);
    void fill(ASTContext const& context);
    void addScope(DeclContext const& scope);
    void addClass(Decl const& declaration);

    llvm::SmallSetVector<DeclContext const*, 16> _namespaces;
    Functions _templateFriends;
    Functions _memberOperators;
  };
} // namespace clang::tidy::aobus
