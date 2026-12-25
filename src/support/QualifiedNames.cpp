// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "QualifiedNames.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclarationName.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLFunctionalExtras.h>

namespace clang::tidy::aobus
{
  namespace
  {
    bool matchesScope(DeclContext const* context, StringRef scope)
    {
      context = context->getRedeclContext();

      if (context->isTranslationUnit())
      {
        return scope.empty();
      }

      auto const* named = dyn_cast<NamedDecl>(context);
      auto const* ns = dyn_cast<NamespaceDecl>(context);

      if (named == nullptr)
      {
        return false;
      }

      if (auto const [outer, name] = scope.rsplit("::");
          (name.empty() ? outer : name) == named->getName() &&
          matchesScope(context->getParent(), name.empty() ? StringRef{} : outer))
      {
        return true;
      }

      return ns != nullptr && ns->isInline() && matchesScope(context->getParent(), scope);
    }

    bool hasNamespaceMember(DeclContext const& context,
                            DeclarationName name,
                            llvm::function_ref<bool(NamedDecl const&)> predicate)
    {
      return llvm::any_of(context.lookup(name), [&](NamedDecl const* found) { return predicate(*found); }) ||
             llvm::any_of(
               context.decls(),
               [&](Decl const* declaration)
               {
                 auto const* ns = dyn_cast<NamespaceDecl>(declaration);
                 return (ns != nullptr && !ns->isStdNamespace() && hasNamespaceMember(*ns, name, predicate)) ||
                        (isa<LinkageSpecDecl, ExportDecl>(declaration) &&
                         hasNamespaceMember(*cast<DeclContext>(declaration), name, predicate));
               });
    }
  } // namespace

  bool hasQualifiedName(NamedDecl const& declaration, StringRef name)
  {
    name.consume_front("::");
    auto const [scope, last] = name.rsplit("::");
    return declaration.getIdentifier() != nullptr && (last.empty() ? scope : last) == declaration.getName() &&
           matchesScope(declaration.getDeclContext(), last.empty() ? StringRef{} : scope);
  }

  bool hasNamespaceMember(ASTContext const& context,
                          DeclarationName name,
                          llvm::function_ref<bool(NamedDecl const&)> predicate)
  {
    return hasNamespaceMember(*context.getTranslationUnitDecl(), name, predicate);
  }

  bool hasAnyQualifiedName(NamedDecl const& declaration, ArrayRef<StringRef> names)
  {
    return llvm::any_of(names, [&declaration](StringRef name) { return hasQualifiedName(declaration, name); });
  }
} // namespace clang::tidy::aobus
