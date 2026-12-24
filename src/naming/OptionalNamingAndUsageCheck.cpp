// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "OptionalNamingAndUsageCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/Stmt.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <llvm/Support/Casting.h>

#include <cstdint>

namespace
{
  constexpr std::int32_t kMaxParentWalkDepth = 12;

  // std::optional's explicit operator bool works in `if (opt)` but not in
  // `bool present = opt;`. Keep has_value() when a bool value is required.
  bool isContextualBoolUse(clang::Expr const* expr, clang::ASTContext& context)
  {
    clang::Stmt const* current = expr;

    for (std::int32_t depth = 0; depth < kMaxParentWalkDepth; ++depth)
    {
      auto const parents = context.getParents(*current);

      if (parents.empty())
      {
        return false;
      }

      auto const& parent = parents[0];

      if (auto const* parentExpr = parent.get<clang::Expr>(); parentExpr != nullptr)
      {
        if (llvm::isa<clang::ParenExpr,
                      clang::ImplicitCastExpr,
                      clang::ExprWithCleanups,
                      clang::MaterializeTemporaryExpr,
                      clang::CXXBindTemporaryExpr>(parentExpr))
        {
          current = parentExpr;
          continue;
        }

        if (auto const* unary = llvm::dyn_cast<clang::UnaryOperator>(parentExpr);
            unary != nullptr && unary->getOpcode() == clang::UO_LNot)
        {
          return true;
        }

        if (auto const* binary = llvm::dyn_cast<clang::BinaryOperator>(parentExpr);
            binary != nullptr && binary->isLogicalOp())
        {
          return true;
        }

        if (auto const* conditional = llvm::dyn_cast<clang::AbstractConditionalOperator>(parentExpr);
            conditional != nullptr && conditional->getCond() == current)
        {
          return true;
        }

        return false;
      }

      if (auto const* ifStmt = parent.get<clang::IfStmt>(); ifStmt != nullptr)
      {
        return ifStmt->getCond() == current;
      }

      if (auto const* whileStmt = parent.get<clang::WhileStmt>(); whileStmt != nullptr)
      {
        return whileStmt->getCond() == current;
      }

      if (auto const* doStmt = parent.get<clang::DoStmt>(); doStmt != nullptr)
      {
        return doStmt->getCond() == current;
      }

      if (auto const* forStmt = parent.get<clang::ForStmt>(); forStmt != nullptr)
      {
        return forStmt->getCond() == current;
      }

      return false;
    }

    return false;
  }
} // namespace

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  OptionalNamingAndUsageCheck::OptionalNamingAndUsageCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _optionalPrefix{Options.get("OptionalPrefix", "opt")}
    , _ignoredPrefix{Options.get("IgnoredPrefix", "_")}
  {
  }

  void OptionalNamingAndUsageCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "OptionalPrefix", _optionalPrefix);
    Options.store(options, "IgnoredPrefix", _ignoredPrefix);
  }

  void OptionalNamingAndUsageCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    auto const isOptionalType = hasType(qualType(hasUnqualifiedDesugaredType(
      recordType(hasDeclaration(classTemplateSpecializationDecl(hasName("::std::optional")))))));

    if (!_optionalPrefix.empty())
    {
      finder->addMatcher(declaratorDecl(isOptionalType).bind("optional_decl"), this);
    }

    // A temporary such as lookup(id).has_value() may need the explicit test for clarity.
    finder->addMatcher(
      cxxMemberCallExpr(
        callee(cxxMethodDecl(hasName("has_value"))),
        on(expr(
          isOptionalType, ignoringParenImpCasts(anyOf(declRefExpr(to(varDecl())), memberExpr(member(fieldDecl())))))))
        .bind("optional_use"),
      this);

    finder->addMatcher(
      cxxStaticCastExpr(hasDestinationType(booleanType()),
                        hasSourceExpression(ignoringParenImpCasts(cxxMemberCallExpr(
                          on(expr(isOptionalType)), callee(cxxConversionDecl(returns(booleanType())))))))
        .bind("optional_use"),
      this);
  }

  void OptionalNamingAndUsageCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;

    if (auto const* decl = result.Nodes.getNodeAs<DeclaratorDecl>("optional_decl"); decl != nullptr)
    {
      if (sm.isInSystemHeader(decl->getLocation()) || decl->getLocation().isMacroID())
      {
        return;
      }

      StringRef name = decl->getName();

      while (!_ignoredPrefix.empty() && name.consume_front(_ignoredPrefix))
      {
      }

      if (name.empty() || name.starts_with_insensitive(_optionalPrefix))
      {
        return;
      }

      using namespace clang::ast_matchers;
      static auto const kInstantiated =
        declaratorDecl(hasAncestor(functionDecl(clang::ast_matchers::isTemplateInstantiation())));

      if (match(kInstantiated, *decl, *result.Context).empty())
      {
        diag(decl->getLocation(), "std::optional %0 %1 should start with '%2' to indicate it is optional")
          << (llvm::isa<FieldDecl>(decl) ? "member" : "variable") << decl << _optionalPrefix;
      }

      return;
    }

    auto const* use = result.Nodes.getNodeAs<Expr>("optional_use");

    if (use == nullptr)
    {
      return;
    }

    if (auto const beginLoc = use->getBeginLoc();
        sm.isInSystemHeader(sm.getSpellingLoc(beginLoc)) || sm.isMacroBodyExpansion(beginLoc))
    {
      return;
    }

    if (llvm::isa<CXXStaticCastExpr>(use))
    {
      diag(sm.getSpellingLoc(use->getExprLoc()),
           "avoid static_cast<bool> for std::optional; use the optional directly in boolean contexts and "
           ".has_value() when materializing bool");
    }
    else if (isContextualBoolUse(use, *result.Context))
    {
      diag(sm.getSpellingLoc(use->getExprLoc()),
           "prefer concise boolean conversion for named optional variables and fields");
    }
  }
} // namespace clang::tidy::aobus
