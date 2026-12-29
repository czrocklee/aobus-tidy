// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseStartsWithCheck.h"

#include "AlgorithmMatch.h"
#include "Instantiations.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/OperationKinds.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersInternal.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLExtras.h>

#include <array>
#include <cstdint>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  void UseStartsWithCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;
    // A custom traits::length need not stop at the first zero code unit.
    auto const traits = recordType(hasDeclaration(classTemplateSpecializationDecl(hasName("::std::char_traits"))));
    auto const stringType =
      classTemplateSpecializationDecl(hasAnyName("::std::basic_string", "::std::basic_string_view"),
                                      hasTemplateArgument(1, refersToType(hasUnqualifiedDesugaredType(traits))));
    auto const text = qualType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(stringType))));
    // A derived class can inherit find() but hide starts_with().
    auto const receiver = on(anyOf(hasType(text), hasType(pointsTo(text))));
    // A user-defined conversion accepted by find() can be ambiguous for starts_with().
    // So can a braced list, or it can have no meaning without the string parameter of find().
    auto const braced =
      anyOf(initListExpr(), cxxConstructExpr(isListInitialization(), unless(cxxTemporaryObjectExpr())));
    auto const needle =
      expr(unless(braced), anyOf(unless(hasType(hasUnqualifiedDesugaredType(recordType()))), hasType(text)));
    auto const find =
      cxxMemberCallExpr(callee(cxxMethodDecl(hasName("find"), ofClass(stringType))),
                        receiver,
                        hasArgument(0, algorithm::asWritten(needle)),
                        optionally(cxxMemberCallExpr(unless(isInTemplateInstantiation())).bind("source")))
        .bind("find_call");
    finder->addMatcher(
      binaryOperator(anyOf(hasOperatorName("=="), hasOperatorName("!=")),
                     hasOperands(ignoringParenImpCasts(find), ignoringParenImpCasts(integerLiteral(equals(0)))))
        .bind("root"),
      this);
  }

  namespace
  {
    // The value can depend on std::is_constant_evaluated().
    bool isConstantEqualTo(Expr const& expr, std::int64_t expected, ASTContext const& context)
    {
      return !expr.isValueDependent() &&
             llvm::all_of(std::to_array({false, true}),
                          [&](bool isConstantEvaluated)
                          {
                            auto value = Expr::EvalResult{};
                            return expr.EvaluateAsInt(value, context, Expr::SE_NoSideEffects, isConstantEvaluated) &&
                                   value.Val.getInt() == expected;
                          });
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

    if (!algorithm::isEditable(*root, *result.SourceManager) || findCall->getNumArgs() < 2 ||
        !isConstantEqualTo(*findCall->getArg(1), 0, *result.Context))
    {
      return;
    }

    if (findCall->getNumArgs() >= 3 && !hasEquivalentNeedleLength(*findCall, *result.Context))
    {
      return;
    }

    if (!findCall->getArg(1)->isDefaultArgument())
    {
      // Instantiations can confirm a written position and count, but cannot establish them on their own.
      auto& proven = _explicitArgsProven[root->getOperatorLoc()];
      proven = proven || result.Nodes.getNodeAs<CXXMemberCallExpr>("source") != nullptr;
    }

    _context = result.Context;
    _findings.push_back({
      .expression = root,
      .message = root->getOpcode() == BO_NE ? "use !starts_with() member instead of find != 0"
                                            : "use starts_with() member instead of find == 0",
    });
  }

  void UseStartsWithCheck::onEndOfTranslationUnit()
  {
    std::erase_if(_findings,
                  [this](Finding const& finding)
                  {
                    auto const proof = _explicitArgsProven.find(finding.expression->getExprLoc());
                    return proof != _explicitArgsProven.end() && !proof->second;
                  });
    reportUnanimous(*this, _context, _findings);
    _findings.clear();
    _explicitArgsProven.clear();
  }
} // namespace clang::tidy::aobus
