// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseStartsWithCheck.h"

#include "AlgorithmHelpers.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/OperationKinds.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersInternal.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/LLVM.h>

#include <cstdint>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    // NOLINTNEXTLINE(readability-identifier-naming) -- AST_MATCHER_P uses one name for a parameter and a private field.
    AST_MATCHER_P(CXXMemberCallExpr, hasWrittenNeedle, ast_matchers::internal::Matcher<Expr>, needle)
    {
      return Node.getNumArgs() != 0 && needle.matches(*Node.getArg(0)->IgnoreUnlessSpelledInSource(), Finder, Builder);
    }
  } // namespace

  void UseStartsWithCheck::registerMatchers(MatchFinder* finder)
  {
    // A custom traits::length need not stop at the first zero code unit.
    auto const traits = recordType(hasDeclaration(classTemplateSpecializationDecl(hasName("::std::char_traits"))));
    auto const stringType =
      classTemplateSpecializationDecl(hasAnyName("::std::basic_string", "::std::basic_string_view"),
                                      hasTemplateArgument(1, refersToType(hasUnqualifiedDesugaredType(traits))));
    auto const text = qualType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(stringType))));
    // A derived class can inherit find() but hide starts_with().
    auto const receiver = on(anyOf(hasType(text), hasType(pointsTo(text))));
    // A user-defined conversion accepted by find() can be ambiguous for starts_with().
    auto const needle = expr(anyOf(unless(hasType(hasUnqualifiedDesugaredType(recordType()))), hasType(text)));
    // Resolve dependent receivers, but never prove an explicit offset or count
    // from the value of a single template instantiation.
    auto const find = cxxMemberCallExpr(callee(cxxMethodDecl(hasName("find"), ofClass(stringType))),
                                        receiver,
                                        hasWrittenNeedle(needle),
                                        anyOf(hasArgument(1, cxxDefaultArgExpr()), unless(isInTemplateInstantiation())))
                        .bind("find_call");
    finder->addMatcher(
      binaryOperator(anyOf(hasOperatorName("=="), hasOperatorName("!=")),
                     hasOperands(ignoringParenImpCasts(find), ignoringParenImpCasts(integerLiteral(equals(0)))))
        .bind("root"),
      this);
  }

  namespace
  {
    bool isConstantEqualTo(Expr const& expr, std::int64_t expected, ASTContext const& context)
    {
      auto value = Expr::EvalResult{};
      return expr.EvaluateAsInt(value, context) && value.Val.getInt() == expected;
    }

    // Counted find() reads through embedded NULs, but starts_with(const CharT*)
    // stops there. Even a count equal to the literal length isn't enough.
    bool hasEquivalentNeedleLength(CXXMemberCallExpr const& findCall, ASTContext const& context)
    {
      auto const* literal = dyn_cast<StringLiteral>(findCall.getArg(0)->IgnoreParenImpCasts());

      if (literal == nullptr || !isConstantEqualTo(*findCall.getArg(2), literal->getLength(), context))
      {
        return false;
      }

      for (std::uint32_t index = 0; index < literal->getLength(); ++index)
      {
        if (literal->getCodeUnit(index) == 0)
        {
          return false;
        }
      }

      return true;
    }
  } // namespace

  void UseStartsWithCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* root = result.Nodes.getNodeAs<BinaryOperator>("root");
    auto const* findCall = result.Nodes.getNodeAs<CXXMemberCallExpr>("find_call");

    if (!algorithm::isFileSpelled(*root) || findCall->getNumArgs() < 2 ||
        !isConstantEqualTo(*findCall->getArg(1), 0, *result.Context))
    {
      return;
    }

    if (findCall->getNumArgs() >= 3 && !hasEquivalentNeedleLength(*findCall, *result.Context))
    {
      return;
    }

    auto const* message = root->getOpcode() == BO_NE ? "use !starts_with() member instead of find != 0"
                                                     : "use starts_with() member instead of find == 0";

    diag(root->getBeginLoc(), message);
  }
} // namespace clang::tidy::aobus
