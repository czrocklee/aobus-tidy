// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "Declarations.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclObjC.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLExtras.h>

namespace clang::tidy::aobus
{
  bool isInFunctionType(ParmVarDecl const& parameter)
  {
    auto const* context = parameter.getDeclContext();
    auto const* function = dyn_cast<FunctionDecl>(context);
    return function != nullptr ? !llvm::is_contained(function->parameters(), &parameter)
                               : !isa<BlockDecl, ObjCMethodDecl, RequiresExprBodyDecl>(context);
  }

  bool isInstantiatedDeclaration(Decl const& declaration)
  {
    return !ast_matchers::match(ast_matchers::isInstantiated(), declaration, declaration.getASTContext()).empty();
  }

  bool isFromStd(Decl const& declaration)
  {
    for (auto const* context = declaration.getDeclContext(); context != nullptr; context = context->getParent())
    {
      if (context->isStdNamespace())
      {
        return true;
      }
    }

    return false;
  }
} // namespace clang::tidy::aobus
