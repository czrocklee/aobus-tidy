// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#include "LookupScope.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/StmtCXX.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Sema/Scope.h>
#include <clang/Sema/Sema.h>

namespace clang::tidy::aobus
{
  namespace
  {
    void addDeclarations(Scope& scope, Stmt const& statement)
    {
      auto const* declarations = dyn_cast<DeclStmt>(statement.stripLabelLikeStatements());

      if (declarations == nullptr)
      {
        return;
      }

      for (auto* decl : declarations->decls())
      {
        if (auto* directive = dyn_cast<UsingDirectiveDecl>(decl); directive != nullptr)
        {
          scope.PushUsingDirective(directive);
        }
        else if (isa<UsingDecl, NamespaceAliasDecl, TypeDecl>(decl))
        {
          scope.AddDecl(decl);
        }
      }
    }

    void addLocals(Scope& scope, ASTContext& context, Expr const& use)
    {
      auto node = DynTypedNode::create(use);

      while (true)
      {
        auto const parents = context.getParents(node);

        if (parents.size() != 1)
        {
          return;
        }

        auto const* child = node.get<Stmt>();
        node = parents[0];

        if (auto const* block = node.get<CompoundStmt>(); block != nullptr)
        {
          for (auto const* statement : block->body())
          {
            if (statement == child)
            {
              break;
            }

            addDeclarations(scope, *statement);
          }
        }
        else if (auto const* parent = node.get<Stmt>();
                 parent != nullptr && isa<IfStmt, SwitchStmt, ForStmt, CXXForRangeStmt>(parent))
        {
          // The init-statement can declare a type alias.
          if (auto const* init = *parent->child_begin(); init != nullptr && init != child)
          {
            addDeclarations(scope, *init);
          }
        }
        else if (auto const* pattern = node.get<TemplateDecl>(); pattern != nullptr)
        {
          for (auto* parameter : *pattern->getTemplateParameters())
          {
            if (isa<TemplateTypeParmDecl, TemplateTemplateParmDecl>(parameter))
            {
              scope.AddDecl(parameter);
            }
          }
        }
      }
    }
  } // namespace

  LookupScope::LookupScope(Sema& sema, DeclContext* enclosing, Expr const& use)
    : _enclosing{sema.TUScope, Scope::DeclScope, sema.getDiagnostics()}
    , _local{&_enclosing, Scope::DeclScope, sema.getDiagnostics()}
  {
    _enclosing.setEntity(enclosing);
    addLocals(_local, sema.getASTContext(), use);

    // The synthetic scope chain skips the namespaces between the innermost one and the translation unit.
    auto const& sm = sema.getSourceManager();
    auto const* space = enclosing->getEnclosingNamespaceContext();

    for (auto const* outer = space->getParent(); outer != nullptr && !outer->isTranslationUnit();
         outer = outer->getParent())
    {
      for (auto* directive : outer->using_directives())
      {
        if (sm.isBeforeInTranslationUnit(directive->getLocation(), use.getExprLoc()))
        {
          _local.PushUsingDirective(directive);
        }
      }
    }
  }
} // namespace clang::tidy::aobus
