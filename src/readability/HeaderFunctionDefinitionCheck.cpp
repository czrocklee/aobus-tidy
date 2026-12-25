// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "HeaderFunctionDefinitionCheck.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Attr.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/StmtCXX.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Casting.h>
#include <llvm/Support/Path.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    bool isHeaderMainFile(SourceManager const& sourceManager)
    {
      auto const mainLocation = sourceManager.getLocForStartOfFile(sourceManager.getMainFileID());
      auto const extension = llvm::sys::path::extension(sourceManager.getFilename(mainLocation));
      return extension.equals_insensitive(".h") || extension.equals_insensitive(".hh") ||
             extension.equals_insensitive(".hpp") || extension.equals_insensitive(".hxx");
    }

    // The name and the start of the definition can expand in different files.
    AST_MATCHER(FunctionDecl, isNamedInMainHeader)
    {
      auto const& sm = Finder->getASTContext().getSourceManager();
      auto const location = sm.getExpansionLoc(Node.getLocation());
      return location.isValid() && sm.isWrittenInMainFile(location) && isHeaderMainFile(sm);
    }

    bool isLambdaCallOperator(FunctionDecl const& function)
    {
      auto const* method = llvm::dyn_cast<CXXMethodDecl>(&function);
      return method != nullptr && method->getParent()->isLambda();
    }

    // Whether the function is in an unnamed class, so no other declaration can name it.
    bool isInUnnamedClass(FunctionDecl const& function)
    {
      for (auto const* context = function.getDeclContext(); context != nullptr; context = context->getParent())
      {
        if (auto const* record = llvm::dyn_cast<CXXRecordDecl>(context);
            record != nullptr && record->getIdentifier() == nullptr && record->getTypedefNameForAnonDecl() == nullptr)
        {
          return true;
        }
      }

      return false;
    }

    bool needsVisibleDefinition(FunctionDecl const& function)
    {
      // A local class cannot define its methods elsewhere.
      if (function.getParentFunctionOrMethod() != nullptr || function.hasAttr<AlwaysInlineAttr>() ||
          isInUnnamedClass(function))
      {
        return true;
      }

      if (function.isConstexpr() || function.getReturnType()->getContainedAutoType() != nullptr)
      {
        return true;
      }

      if (auto const templatedKind = function.getTemplatedKind(); templatedKind == FunctionDecl::TK_NonTemplate)
      {
        return function.getDeclContext()->isDependentContext() ||
               function.getLexicalDeclContext()->isDependentContext();
      }

      if (function.getTemplateSpecializationKind() == TSK_ExplicitSpecialization)
      {
        // No declaration outside a class template can name its member specialization. An instantiation repeats it.
        auto const* context = function.getLexicalDeclContext();
        auto const* record = llvm::dyn_cast<CXXRecordDecl>(context);
        return context->isDependentContext() ||
               (record != nullptr && record->getTemplateInstantiationPattern() != nullptr);
      }

      return true;
    }

    class NestedExecutableDefinitionVisitor final : public RecursiveASTVisitor<NestedExecutableDefinitionVisitor>
    {
    public:
      // Match RecursiveASTVisitor's customization signatures; the nodes are only inspected.
      bool VisitLambdaExpr(LambdaExpr* /*expression*/)
      {
        _found = true;
        return false;
      }

      bool VisitStmtExpr(StmtExpr* /*expression*/)
      {
        _found = true;
        return false;
      }

      bool VisitFunctionDecl(FunctionDecl* function)
      {
        if (function->doesThisDeclarationHaveABody())
        {
          _found = true;
          return false;
        }

        return true;
      }

      bool hasFoundBody() const { return _found; }

    private:
      bool _found = false;
    };

    bool isSimpleStatement(Stmt& statement)
    {
      if (!llvm::isa<ReturnStmt, CoreturnStmt, Expr, DeclStmt>(statement))
      {
        return false;
      }

      auto visitor = NestedExecutableDefinitionVisitor{};
      visitor.TraverseStmt(&statement);
      return !visitor.hasFoundBody();
    }

    bool hasAllowedBody(FunctionDecl const& function)
    {
      auto const* body = function.getBody();

      if (auto const* coroutine = llvm::dyn_cast_or_null<CoroutineBodyStmt>(body); coroutine != nullptr)
      {
        body = coroutine->getBody();
      }

      auto const* compound = llvm::dyn_cast_or_null<CompoundStmt>(body);

      if (compound == nullptr)
      {
        return false;
      }

      if (compound->body_empty())
      {
        return true;
      }

      return compound->size() == 1 && isSimpleStatement(**compound->body_begin());
    }
  } // namespace

  void HeaderFunctionDefinitionCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(
      functionDecl(isDefinition(), isNamedInMainHeader(), unless(isExpansionInSystemHeader())).bind("function"), this);
  }

  void HeaderFunctionDefinitionCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* function = result.Nodes.getNodeAs<FunctionDecl>("function");

    if (function == nullptr || function->isImplicit() || function->isDeleted() || function->isDefaulted() ||
        isLambdaCallOperator(*function) || needsVisibleDefinition(*function) || hasAllowedBody(*function))
    {
      return;
    }

    auto const location = result.SourceManager->getExpansionLoc(function->getLocation());
    diag(location,
         "move non-trivial function definition %0 out of the header; ordinary header definitions "
         "may contain only "
         "an empty body or one simple statement")
      << function;
  }
} // namespace clang::tidy::aobus
