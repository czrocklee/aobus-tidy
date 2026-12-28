// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseRangesContainsCheck.h"

#include "AlgorithmMatch.h"
#include "Instantiations.h"
#include "RangeAlgorithms.h"
#include "analysis/QualifiedNames.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>

#include <vector>

using clang::ast_matchers::BoundNodes;
using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  void UseRangesContainsCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;
    // The range overload takes (range, value, projection); the iterator overload has four parameters.
    auto const rangeCall = allOf(hasOverloadedOperatorName("()"), callee(cxxMethodDecl(parameterCountIs(3))));
    auto const find = cxxOperatorCallExpr(rangeCall,
                                          hasArgument(0, declRefExpr(to(varDecl(hasName("::std::ranges::find"))))),
                                          hasArgument(1, expr().bind("range")))
                        .bind("find");
    auto const search = hasOperands(algorithm::asWritten(find), algorithm::asWritten(algorithm::rangeEnd()));

    auto const count = ignoringParenImpCasts(
      cxxOperatorCallExpr(rangeCall,
                          hasArgument(0, declRefExpr(to(varDecl(hasName("::std::ranges::count"))))),
                          hasArgument(1, expr().bind("range")))
        .bind("count"));
    auto const zero = ignoringParenImpCasts(integerLiteral(equals(0)));
    auto const operands = anyOf(search, hasOperands(count, zero));

    algorithm::matchSearchComparisons(*finder, this, operands);
    auto const positive =
      binaryOperator(hasOperatorName(">"), hasLHS(count), hasRHS(zero), unless(hasAncestor(expr(requiresExpr()))));
    finder->addMatcher(positive.bind("greater"), this);
  }

  namespace
  {
    bool isEmptyIdentity(Expr const& projection)
    {
      auto const* record = projection.getType()->getAsCXXRecordDecl();

      if (record == nullptr || !hasQualifiedName(*record, "std::identity"))
      {
        return false;
      }

      // A function returning std::identity may still have to run. Only omit an empty initializer.
      auto const* init = projection.IgnoreParenImpCasts();

      if (auto const* cast = dyn_cast<CXXFunctionalCastExpr>(init); cast != nullptr)
      {
        init = cast->getSubExpr();
      }

      if (auto const* list = dyn_cast<InitListExpr>(init); list != nullptr)
      {
        auto const* written = list->getSyntacticForm();
        return (written != nullptr ? written : list)->getNumInits() == 0;
      }

      auto const* construct = dyn_cast<CXXConstructExpr>(init);
      return construct != nullptr && construct->getNumArgs() == 0;
    }

    bool isPlainScalar(QualType type)
    {
      return !type.isNull() && type->isScalarType() && !type->isEnumeralType() && !type.isVolatileQualified();
    }

    FieldDecl const* scalarField(Expr const& projection)
    {
      auto const* address = dyn_cast<UnaryOperator>(projection.IgnoreParenImpCasts());

      if (address == nullptr || address->getOpcode() != UO_AddrOf)
      {
        return nullptr;
      }

      auto const* ref = dyn_cast<DeclRefExpr>(address->getSubExpr()->IgnoreParens());
      auto const* field = ref != nullptr ? dyn_cast<FieldDecl>(ref->getDecl()) : nullptr;
      return field != nullptr && isPlainScalar(field->getType()) ? field : nullptr;
    }

    bool canShortenCount(CallExpr const& count, bool identity, ASTContext& context)
    {
      auto const& range = *count.getArg(1);
      auto const* field = identity ? nullptr : scalarField(*count.getArg(3));

      if ((!identity && field == nullptr) || !isPlainScalar(count.getArg(2)->getType()) ||
          !algorithm::isStableRange(range) || !algorithm::isMultipassRange(range, context))
      {
        return false;
      }

      // count still compares the elements after the first match. Even an implicit conversion can run user code.
      auto const element = countElementType(range, context);

      if (field == nullptr)
      {
        return isPlainScalar(element);
      }

      // INVOKE can reach a member through a pointer-like element's operator* instead of reading the object directly.
      auto const* object = element.isNull() ? nullptr : element->getAsCXXRecordDecl();
      auto const* owner = cast<CXXRecordDecl>(field->getParent());
      return object != nullptr && !element.isVolatileQualified() &&
             (declaresSameEntity(object, owner) || (object->hasDefinition() && object->isDerivedFrom(owner)));
    }

    StringRef messageFor(BoundNodes const& nodes, Expr const& projection, bool omitIdentity)
    {
      bool const negate = nodes.getNodeAs<Expr>("equal") != nullptr;

      if (omitIdentity)
      {
        return negate ? "use !std::ranges::contains; omit the identity projection"
                      : "use std::ranges::contains; omit the identity projection";
      }

      if (!projection.isDefaultArgument())
      {
        return negate ? "use !std::ranges::contains; keep the projection"
                      : "use std::ranges::contains; keep the projection";
      }

      bool const isSearch = nodes.getNodeAs<CallExpr>("find") != nullptr;

      if (negate)
      {
        return isSearch ? "use !std::ranges::contains instead of std::ranges::find == end"
                        : "use !std::ranges::contains instead of std::ranges::count == 0";
      }

      if (nodes.getNodeAs<Expr>("greater") != nullptr)
      {
        return "use std::ranges::contains instead of std::ranges::count > 0";
      }

      return isSearch ? "use std::ranges::contains instead of std::ranges::find != end"
                      : "use std::ranges::contains instead of std::ranges::count != 0";
    }
  } // namespace

  void UseRangesContainsCheck::check(MatchFinder::MatchResult const& result)
  {
    if (algorithm::isEditableComparison(result.Nodes, *result.SourceManager))
    {
      _context = result.Context;
      _candidates.push_back(result.Nodes);
    }
  }

  void UseRangesContainsCheck::onEndOfTranslationUnit()
  {
    auto findings = std::vector<Finding>{};

    for (auto const& nodes : _candidates)
    {
      auto const* count = nodes.getNodeAs<CallExpr>("count");
      auto const* call = count != nullptr ? count : nodes.getNodeAs<CallExpr>("find");
      auto const* projection = call->getArg(3);
      bool const explicitProjection = !projection->isDefaultArgument();
      bool const omitIdentity = explicitProjection && isEmptyIdentity(*projection);
      bool const canReplace = count == nullptr
                                ? algorithm::isEndOfSearchRange(nodes, *_context)
                                : canShortenCount(*count, !explicitProjection || omitIdentity, *_context);

      if (canReplace)
      {
        findings.push_back({
          .expression = algorithm::findComparison(nodes),
          .message = messageFor(nodes, *projection, omitIdentity),
        });
      }
    }

    reportUnanimous(*this, _context, findings);
    _candidates.clear();
  }
} // namespace clang::tidy::aobus
