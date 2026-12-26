// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/Expr.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersInternal.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>

namespace clang::tidy::aobus::algorithm
{
  // Whether the whole expression can be edited: in the file, or inside one macro argument.
  bool isEditable(Expr const& expr, SourceManager const& sm);
  bool isStableRange(Expr const& range, Expr const* sameAs = nullptr);

  // The range in `range.begin()`, `std::begin(range)` or `std::ranges::begin(range)`, and their const variants.
  // Only for ranges whose cbegin() and cend() are known to match begin() and end().
  Expr const* beginRange(Expr const& expr);
  Expr const* endRange(Expr const& expr);
  // Whether that expression calls cbegin(), whose iterators show even a mutable range as constant.
  bool isConstBegin(Expr const& expr);

  // Strip what the compiler added, such as the conversion of an iterator to a const_iterator.
  // NOLINTNEXTLINE(readability-identifier-naming) -- AST_MATCHER_P uses one name for a parameter and a private field.
  AST_MATCHER_P(Expr, asWritten, ast_matchers::internal::Matcher<Expr>, inner)
  {
    return inner.matches(*Node.IgnoreUnlessSpelledInSource(), Finder, Builder);
  }

  // The comparison that `matchSearchComparisons()` found.
  Expr const* findComparison(ast_matchers::BoundNodes const& nodes);
  bool isEditableComparison(ast_matchers::BoundNodes const& nodes, SourceManager const& sm);

  // Whether a comparison that matched `rangeEnd()` compares with the end that the search used for its range. This asks
  // Clang, so wait for the end of the translation unit.
  bool isEndOfSearchRange(ast_matchers::BoundNodes const& nodes, ASTContext const& context);

  // List erasure unlinks nodes, unlike remove followed by erasure of the tail.
  inline auto erasableSequenceType()
  {
    using namespace ast_matchers;
    auto const sequence =
      classTemplateSpecializationDecl(hasAnyName("::std::vector", "::std::deque", "::std::basic_string"));
    return qualType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(sequence))));
  }

  inline auto erasableSequence()
  {
    return ast_matchers::hasType(erasableSequenceType());
  }

  // A range that can be read several times. Even one read more or less of a volatile element could be noticeable.
  inline auto multipassRange()
  {
    using namespace ast_matchers;
    auto const isVolatile = qualType(isVolatileQualified());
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
                                                                  "::std::unordered_multimap"),
                                                       unless(hasTemplateArgument(0, refersToType(isVolatile))));
    return anyOf(erasableSequence(),
                 hasType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(other)))),
                 hasType(hasUnqualifiedDesugaredType(arrayType(unless(hasElementType(isVolatile))))));
  }

  bool isMultipassRange(Expr const& range, ASTContext& context);
  // Only for arrays and known standard containers matched by multipassRange().
  QualType rangeValueType(QualType range, ASTContext const& context);

  // Visit resolved calls in template instantiations, but not the synthesized
  // == inside a rewritten != (which would reverse the advice).
  inline void matchSearchComparisons(ast_matchers::MatchFinder& finder,
                                     ast_matchers::MatchFinder::MatchCallback* check,
                                     auto const& operands)
  {
    using namespace ast_matchers;
    auto const synthesized =
      anyOf(hasParent(cxxRewrittenBinaryOperator()), hasParent(unaryOperator(hasParent(cxxRewrittenBinaryOperator()))));
    // A requirement can test for a member end() that the replacement would not need.
    auto const query = unless(hasAncestor(expr(requiresExpr())));
    auto const add = [&](auto const& binary)
    {
      finder.addMatcher(binary(hasOperatorName("=="), operands, unless(synthesized), query).bind("equal"), check);
      finder.addMatcher(binary(hasOperatorName("!="), operands, query).bind("unequal"), check);
    };
    add(binaryOperator);
    add(cxxOperatorCallExpr);
    add(cxxRewrittenBinaryOperator);
  }

  inline auto rangeEnd()
  {
    using namespace ast_matchers;
    auto const object = expr().bind("endRange");
    auto const memberEnd = cxxMethodDecl(hasAnyName("end", "cend"));
    auto const freeEnd = functionDecl(hasAnyName("::std::end", "::std::cend"));
    auto const rangesEnd = varDecl(hasAnyName("::std::ranges::end", "::std::ranges::cend"));
    return expr(anyOf(cxxMemberCallExpr(callee(memberEnd), argumentCountIs(0), onImplicitObjectArgument(object)),
                      callExpr(callee(freeEnd), argumentCountIs(1), hasArgument(0, object)),
                      cxxOperatorCallExpr(hasOverloadedOperatorName("()"),
                                          argumentCountIs(2),
                                          hasArgument(0, declRefExpr(to(rangesEnd))),
                                          hasArgument(1, object))))
      .bind("end");
  }
} // namespace clang::tidy::aobus::algorithm
