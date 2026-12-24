// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseIfInitStatementCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <clang/Lex/Lexer.h>

#include <algorithm>
#include <iterator>
#include <string>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    class UsageVisitor : public RecursiveASTVisitor<UsageVisitor>
    {
    public:
      explicit UsageVisitor(VarDecl const* varDecl)
        : _varDecl{varDecl}
      {
      }

      bool VisitDeclRefExpr(DeclRefExpr* declRefExpr)
      {
        if (declRefExpr->getDecl() == _varDecl)
        {
          _found = true;
          return false;
        }

        return true;
      }

      bool hasFoundMatch() const { return _found; }

    private:
      VarDecl const* _varDecl;
      bool _found{false};
    };

    bool isUsedInside(VarDecl const* varDecl, Stmt* target)
    {
      auto visitor = UsageVisitor{varDecl};
      visitor.TraverseStmt(target);
      return visitor.hasFoundMatch();
    }

    bool isEligibleVarDecl(VarDecl const* varDecl, DeclStmt const* decl, SourceManager const& sm)
    {
      if (varDecl == nullptr || !varDecl->hasInit() || varDecl->isConstexpr() ||
          varDecl->getStorageClass() == SC_Static)
      {
        return false;
      }

      auto const declRange = decl->getSourceRange();
      return sm.getSpellingLineNumber(declRange.getBegin()) == sm.getSpellingLineNumber(declRange.getEnd());
    }

    bool isEligibleControlStmt(Stmt const* target)
    {
      if (auto const* ifStmt = dyn_cast<IfStmt>(target); ifStmt != nullptr)
      {
        return !ifStmt->hasInitStorage() && ifStmt->getConditionVariable() == nullptr;
      }

      if (auto const* switchStmt = dyn_cast<SwitchStmt>(target); switchStmt != nullptr)
      {
        return !switchStmt->hasInitStorage() && switchStmt->getConditionVariable() == nullptr;
      }

      return false;
    }
  } // namespace

  UseIfInitStatementCheck::UseIfInitStatementCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}, _raii{Options}, _maxDeclarationLength{Options.get("MaxDeclarationLength", 60U)}
  {
  }

  void UseIfInitStatementCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    _raii.storeOptions(Options, options);
    Options.store(options, "MaxDeclarationLength", _maxDeclarationLength);
  }

  void UseIfInitStatementCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;
    finder->addMatcher(compoundStmt().bind("block"), this);
    finder->addMatcher(ifStmt(hasConditionVariableStatement(declStmt(hasSingleDecl(varDecl().bind("condVar")))),
                              unless(hasInitStatement(anything()))),
                       this);
  }

  void UseIfInitStatementCheck::check(MatchFinder::MatchResult const& result)
  {
    if (result.Nodes.getNodeAs<VarDecl>("condVar") != nullptr)
    {
      handleImplicitIf(result);
    }
    else
    {
      handleExplicitBlock(result);
    }
  }

  void UseIfInitStatementCheck::handleImplicitIf(MatchFinder::MatchResult const& result)
  {
    auto const* condVar = result.Nodes.getNodeAs<VarDecl>("condVar");
    auto const loc = condVar->getBeginLoc();

    if (loc.isMacroID() || result.SourceManager->isInSystemHeader(loc))
    {
      return;
    }

    if (auto const type = condVar->getType().getNonReferenceType();
        type->isPointerType() || type->isObjCObjectPointerType())
    {
      diag(loc, "prefer explicit init-statement style with pointer syntax: if (auto* var = expr; var != nullptr)");
    }
    else if (type->isMemberPointerType())
    {
      diag(loc, "prefer explicit init-statement style: if (auto var = expr; var != nullptr)");
    }
    else if ((type->isIntegralOrUnscopedEnumerationType() && !type->isBooleanType()) || type->isRealFloatingType())
    {
      diag(loc, "prefer explicit init-statement style: if (auto var = expr; var != 0)");
    }
    else
    {
      diag(loc, "prefer explicit init-statement style: if (auto var = expr; var)");
    }
  }

  void UseIfInitStatementCheck::handleExplicitBlock(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const* block = result.Nodes.getNodeAs<CompoundStmt>("block");

    if (block->size() < 2)
    {
      return;
    }

    auto const body = block->body();

    for (auto const* target = std::next(body.begin()); target != body.end(); ++target)
    {
      auto const* decl = dyn_cast_or_null<DeclStmt>(*std::prev(target));

      if (decl == nullptr || !decl->isSingleDecl() || !isEligibleControlStmt(*target) ||
          decl->getBeginLoc().isMacroID() || sm.isInSystemHeader(decl->getBeginLoc()))
      {
        continue;
      }

      auto const* varDecl = dyn_cast<VarDecl>(decl->getSingleDecl());

      if (!isEligibleVarDecl(varDecl, decl, sm))
      {
        continue;
      }

      auto const declText =
        Lexer::getSourceText(CharSourceRange::getTokenRange(varDecl->getBeginLoc(), varDecl->getEndLoc()),
                             sm,
                             result.Context->getLangOpts());

      // Moving a guard into the init-statement could release its resource at
      // the end of the if or switch, even if nothing reads it afterward.
      if (declText.empty() || declText.size() > _maxDeclarationLength ||
          _raii.isScopedOrRaiiType(varDecl->getType(), *result.Context) || !isUsedInside(varDecl, *target))
      {
        continue;
      }

      if (std::any_of(std::next(target), body.end(), [varDecl](Stmt* stmt) { return isUsedInside(varDecl, stmt); }))
      {
        continue;
      }

      auto const varName = isa<DecompositionDecl>(varDecl) ? "[...]" : "'" + varDecl->getName().str() + "'";
      diag(decl->getBeginLoc(),
           "variable %0 is only used inside the following '%1' statement; move its "
           "declaration into the init-statement")
        << varName << (isa<IfStmt>(*target) ? "if" : "switch");
    }
  }
} // namespace clang::tidy::aobus
