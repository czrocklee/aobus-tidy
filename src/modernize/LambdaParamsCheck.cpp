// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "LambdaParamsCheck.h"

#include <clang/AST/DeclCXX.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/SourceManager.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    AST_MATCHER(LambdaExpr, hasEmptyParameterList)
    {
      auto const* call = Node.getCallOperator();
      return Node.hasExplicitParameters() && call->getNumParams() == 0 && !call->isVariadic() &&
             !call->getTrailingRequiresClause();
    }
  } // namespace

  void LambdaParamsCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(lambdaExpr(hasEmptyParameterList(), unless(isInTemplateInstantiation())).bind("lambda"), this);
  }

  void LambdaParamsCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* lambda = result.Nodes.getNodeAs<LambdaExpr>("lambda");

    if (auto const loc = lambda->getBeginLoc(); loc.isMacroID() || result.SourceManager->isInSystemHeader(loc))
    {
      return;
    }

    auto const* info = lambda->getCallOperator()->getTypeSourceInfo();

    if (info == nullptr)
    {
      return;
    }

    // Removing () can move a function type attribute onto the call operator itself.
    auto const function = info->getTypeLoc().getAs<FunctionTypeLoc>();

    if (function.isNull())
    {
      return;
    }

    if (auto const parens = function.getParensRange();
        parens.isValid() && parens.getBegin().isFileID() && parens.getEnd().isFileID())
    {
      diag(parens.getBegin(), "omit empty parameter list '()' in lambda");
    }
  }
} // namespace clang::tidy::aobus
