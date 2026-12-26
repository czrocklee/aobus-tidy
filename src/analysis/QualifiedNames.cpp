// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "QualifiedNames.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLExtras.h>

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

      if (named == nullptr || named->getIdentifier() == nullptr)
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
  } // namespace

  bool hasQualifiedName(NamedDecl const& declaration, StringRef name)
  {
    name.consume_front("::");
    auto const [scope, last] = name.rsplit("::");
    return declaration.getIdentifier() != nullptr && (last.empty() ? scope : last) == declaration.getName() &&
           matchesScope(declaration.getDeclContext(), last.empty() ? StringRef{} : scope);
  }

  bool hasAnyQualifiedName(NamedDecl const& declaration, ArrayRef<StringRef> names)
  {
    return llvm::any_of(names, [&declaration](StringRef name) { return hasQualifiedName(declaration, name); });
  }

  bool containsQualifiedName(ArrayRef<StringRef> names, StringRef qualifiedName)
  {
    return llvm::any_of(names,
                        [qualifiedName](StringRef name)
                        {
                          name.consume_front("::");
                          return name == qualifiedName;
                        });
  }
} // namespace clang::tidy::aobus
