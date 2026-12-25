// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseEraseIfCheck.h"

#include "AlgorithmHelpers.h"
#include "support/Instantiations.h"

#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Stmt.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/LLVM.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    bool isSameRange(Expr const& receiver, Expr const* range)
    {
      return range != nullptr && algorithm::isStableRange(receiver, range);
    }

    // A label or an attribute can precede a statement.
    AST_MATCHER(Stmt, isStatementPrefix)
    {
      return isa<LabelStmt, AttributedStmt>(Node);
    }
  } // namespace

  void UseEraseIfCheck::registerMatchers(MatchFinder* finder)
  {
    auto const pointer = hasType(pointsTo(algorithm::erasableSequenceType()));
    auto const receiver = expr(anyOf(algorithm::erasableSequence(), pointer)).bind("receiver");
    auto const erase =
      cxxMemberCallExpr(callee(cxxMethodDecl(hasName("erase"))), argumentCountIs(2), on(receiver)).bind("erase");
    // Member erase returns an iterator, but std::erase and std::erase_if return a count.
    // Even a compound statement can use the result inside a GNU statement expression.
    auto const body = expr(ignoringImplicit(expr(equalsBoundNode("erase"))));
    auto const discarded =
      hasParent(stmt(anyOf(compoundStmt(unless(hasParent(stmtExpr()))),
                           explicitCastExpr(hasDestinationType(voidType())),
                           isStatementPrefix(),
                           switchCase(has(body)),
                           ifStmt(anyOf(hasThen(body), hasElse(body))),
                           mapAnyOf(forStmt, cxxForRangeStmt, whileStmt, doStmt).with(hasBody(body)))));
    auto const statement = anyOf(discarded, hasParent(exprWithCleanups(discarded)));
    finder->addMatcher(cxxMemberCallExpr(erase, anyOf(statement, hasParent(cxxBindTemporaryExpr(statement)))), this);
  }

  void UseEraseIfCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* erase = result.Nodes.getNodeAs<CXXMemberCallExpr>("erase");
    auto const* receiver = result.Nodes.getNodeAs<Expr>("receiver");
    auto const* remove = dyn_cast<CallExpr>(erase->getArg(0)->IgnoreImplicitAsWritten()->IgnoreParens());

    if (!algorithm::isEditable(*erase, *result.SourceManager) || remove == nullptr || remove->getNumArgs() != 3)
    {
      return;
    }

    auto const* callee = remove->getDirectCallee();
    auto const* reference = dyn_cast<DeclRefExpr>(remove->getCallee()->IgnoreParenImpCasts());

    // Explicit template arguments can convert the value or the predicate.
    if (callee == nullptr || reference == nullptr || reference->hasExplicitTemplateArgs() ||
        callee->getIdentifier() == nullptr || !callee->isInStdNamespace() ||
        (callee->getName() != "remove_if" && callee->getName() != "remove") ||
        !isSameRange(*receiver, algorithm::beginRange(*remove->getArg(0))) ||
        !isSameRange(*receiver, algorithm::endRange(*remove->getArg(1))) ||
        !isSameRange(*receiver, algorithm::endRange(*erase->getArg(1))))
    {
      return;
    }

    _context = result.Context;
    _findings.push_back({
      .expression = erase,
      .message = callee->getName() == "remove_if" ? "use std::erase_if instead of erase-remove_if idiom"
                                                  : "use std::erase instead of erase-remove idiom",
    });
  }

  void UseEraseIfCheck::onEndOfTranslationUnit()
  {
    if (_context != nullptr)
    {
      reportUnanimous(_findings,
                      *_context,
                      [this](Finding const& finding) { diag(finding.expression->getBeginLoc(), finding.message); });
    }

    _findings.clear();
  }
} // namespace clang::tidy::aobus
