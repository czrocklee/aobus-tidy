// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseEraseIfCheck.h"

#include "AlgorithmHelpers.h"

#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    bool isEndpoint(Expr const* argument, Expr const& receiver, StringRef name)
    {
      auto const* call = dyn_cast<CXXMemberCallExpr>(argument->IgnoreImplicitAsWritten()->IgnoreParens());

      if (call == nullptr || call->getNumArgs() != 0)
      {
        return false;
      }

      auto const* method = call->getMethodDecl();
      return method != nullptr && method->getIdentifier() != nullptr && method->getName() == name &&
             algorithm::isStableRange(receiver, call->getImplicitObjectArgument());
    }
  } // namespace

  void UseEraseIfCheck::registerMatchers(MatchFinder* finder)
  {
    auto const erase = cxxMemberCallExpr(callee(cxxMethodDecl(hasName("erase"))),
                                         argumentCountIs(2),
                                         on(expr(algorithm::erasableSequence()).bind("receiver")))
                         .bind("erase");
    // Member erase returns an iterator, but std::erase and std::erase_if return a count.
    // Even a compound statement can use the result inside a GNU statement expression.
    auto const body = expr(ignoringImplicit(expr(equalsBoundNode("erase"))));
    auto const discarded =
      hasParent(stmt(anyOf(compoundStmt(unless(hasParent(stmtExpr()))),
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

    if (!algorithm::isFileSpelled(*erase) || remove == nullptr || remove->getNumArgs() != 3)
    {
      return;
    }

    auto const* callee = remove->getDirectCallee();

    if (callee == nullptr || callee->getIdentifier() == nullptr || !callee->isInStdNamespace() ||
        (callee->getName() != "remove_if" && callee->getName() != "remove") ||
        !isEndpoint(remove->getArg(0), *receiver, "begin") || !isEndpoint(remove->getArg(1), *receiver, "end") ||
        !isEndpoint(erase->getArg(1), *receiver, "end"))
    {
      return;
    }

    diag(erase->getBeginLoc(),
         callee->getName() == "remove_if" ? "use std::erase_if instead of erase-remove_if idiom"
                                          : "use std::erase instead of erase-remove idiom");
  }
} // namespace clang::tidy::aobus
