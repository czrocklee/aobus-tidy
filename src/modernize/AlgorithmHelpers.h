// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/Expr.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>

namespace clang::tidy::aobus::algorithm
{
  bool isFileSpelled(Expr const& expr);
  bool isStableRange(Expr const& range, Expr const* sameAs = nullptr);
  bool isEndOfSearchRange(ast_matchers::BoundNodes const& nodes);

  // List erasure unlinks nodes, unlike remove followed by erasure of the tail.
  inline auto erasableSequence()
  {
    using namespace ast_matchers;
    return hasType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(
      classTemplateSpecializationDecl(hasAnyName("::std::vector", "::std::deque", "::std::basic_string"))))));
  }

  inline auto multipassRange()
  {
    using namespace ast_matchers;
    auto const other = classTemplateSpecializationDecl(hasAnyName("::std::array",
                                                                  "::std::span",
                                                                  "::std::basic_string_view",
                                                                  "::std::initializer_list",
                                                                  "::std::list",
                                                                  "::std::forward_list",
                                                                  "::std::set",
                                                                  "::std::multiset",
                                                                  "::std::map",
                                                                  "::std::multimap",
                                                                  "::std::unordered_set",
                                                                  "::std::unordered_multiset",
                                                                  "::std::unordered_map",
                                                                  "::std::unordered_multimap"));
    return anyOf(erasableSequence(),
                 hasType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(other)))),
                 hasType(arrayType()));
  }

  // Visit resolved calls in template instantiations, but not the synthesized
  // == inside a rewritten != (which would reverse the advice).
  inline void matchSearchComparisons(ast_matchers::MatchFinder& finder,
                                     ast_matchers::MatchFinder::MatchCallback* check,
                                     auto const& operands)
  {
    using namespace ast_matchers;
    auto const synthesized =
      anyOf(hasParent(cxxRewrittenBinaryOperator()), hasParent(unaryOperator(hasParent(cxxRewrittenBinaryOperator()))));
    auto const add = [&](auto const& binary)
    {
      finder.addMatcher(binary(hasOperatorName("=="), operands, unless(synthesized)).bind("equal"), check);
      finder.addMatcher(binary(hasOperatorName("!="), operands).bind("unequal"), check);
    };
    add(binaryOperator);
    add(cxxOperatorCallExpr);
    add(cxxRewrittenBinaryOperator);
  }

  inline auto rangeEnd()
  {
    using namespace ast_matchers;
    auto const object = expr().bind("endRange");
    auto const memberEnd = cxxMethodDecl(hasAnyName("end", "cend")).bind("accessor");
    auto const freeEnd = functionDecl(hasAnyName("::std::end", "::std::cend")).bind("accessor");
    auto const rangesEnd = varDecl(hasAnyName("::std::ranges::end", "::std::ranges::cend")).bind("accessor");
    return expr(anyOf(cxxMemberCallExpr(callee(memberEnd), argumentCountIs(0), onImplicitObjectArgument(object)),
                      callExpr(callee(freeEnd), argumentCountIs(1), hasArgument(0, object)),
                      cxxOperatorCallExpr(hasOverloadedOperatorName("()"),
                                          argumentCountIs(2),
                                          hasArgument(0, declRefExpr(to(rangesEnd))),
                                          hasArgument(1, object))));
  }

  inline auto containerEnd()
  {
    using namespace ast_matchers;
    return cxxMemberCallExpr(callee(cxxMethodDecl(hasName("end"))),
                             argumentCountIs(0),
                             on(declRefExpr(to(varDecl(equalsBoundNode("container"))))));
  }

  inline auto wholeContainer()
  {
    using namespace ast_matchers;
    auto const begin = cxxMemberCallExpr(callee(cxxMethodDecl(hasName("begin"))),
                                         argumentCountIs(0),
                                         on(declRefExpr(multipassRange(), to(varDecl().bind("container")))));
    return allOf(hasArgument(0, begin), hasArgument(1, containerEnd()));
  }
} // namespace clang::tidy::aobus::algorithm
