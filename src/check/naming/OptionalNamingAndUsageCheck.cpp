// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "OptionalNamingAndUsageCheck.h"

#include "analysis/Conversions.h"
#include "analysis/LookupIndex.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/OperatorKinds.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Casting.h>

#include <cstddef>
#include <cstdint>
#include <optional>

namespace
{
  constexpr std::int32_t kMaxParentWalkDepth = 12;

  clang::Expr const* parentExpr(clang::Expr const& expr, clang::ASTContext& context)
  {
    auto const* current = &expr;

    while (true)
    {
      auto const parents = context.getParents(*current);
      current = parents.empty() ? nullptr : parents[0].get<clang::Expr>();

      if (!llvm::isa_and_nonnull<clang::ParenExpr, clang::ImplicitCastExpr>(current))
      {
        return current;
      }
    }
  }

  bool isNegated(clang::Expr const& expr, clang::ASTContext& context)
  {
    auto const* unary = llvm::dyn_cast_or_null<clang::UnaryOperator>(parentExpr(expr, context));
    return unary != nullptr && unary->getOpcode() == clang::UO_LNot;
  }

  bool isConvertedToBool(clang::Expr const& expr, clang::ASTContext& context)
  {
    auto const* cast = llvm::dyn_cast_or_null<clang::ExplicitCastExpr>(parentExpr(expr, context));
    return cast != nullptr && cast->getTypeAsWritten()->isBooleanType();
  }

  template<class... Statements>
  bool isConditionOf(clang::DynTypedNode const& parent, clang::Stmt const* expr)
  {
    auto const hasCondition = [expr](auto const* statement)
    { return statement != nullptr && statement->getCond() == expr; };
    return (hasCondition(parent.get<Statements>()) || ...);
  }

  struct BooleanContext final
  {
    // The operator that needs the bool, or none for a condition.
    clang::OverloadedOperatorKind operation = clang::OO_None;
    clang::Expr const* otherOperand = nullptr;
    bool isUserDefined = false;
  };

  // std::optional's explicit operator bool works in `if (opt)` but not in
  // `bool present = opt;`. Keep has_value() when a bool value is required.
  // Returns nothing if the use stores a bool.
  std::optional<BooleanContext> findBooleanContext(clang::Expr const* expr, clang::ASTContext& context)
  {
    clang::Stmt const* current = expr;

    for (std::int32_t depth = 0; depth < kMaxParentWalkDepth; ++depth)
    {
      auto const parents = context.getParents(*current);

      if (parents.empty())
      {
        return std::nullopt;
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

        if (auto const* call = llvm::dyn_cast<clang::CXXOperatorCallExpr>(parentExpr);
            call != nullptr &&
            llvm::is_contained({clang::OO_Exclaim, clang::OO_AmpAmp, clang::OO_PipePipe}, call->getOperator()))
        {
          return BooleanContext{.operation = call->getOperator(), .isUserDefined = true};
        }

        if (auto const* unary = llvm::dyn_cast<clang::UnaryOperator>(parentExpr);
            unary != nullptr && unary->getOpcode() == clang::UO_LNot)
        {
          // Without has_value(), !!opt would hide a conversion to bool.
          return isNegated(*unary, context) ? std::nullopt
                                            : std::optional{BooleanContext{.operation = clang::OO_Exclaim}};
        }

        if (auto const* binary = llvm::dyn_cast<clang::BinaryOperator>(parentExpr);
            binary != nullptr && binary->isLogicalOp())
        {
          return BooleanContext{
            .operation = clang::BinaryOperator::getOverloadedOperator(binary->getOpcode()),
            .otherOperand = binary->getLHS() == current ? binary->getRHS() : binary->getLHS(),
          };
        }
      }

      if (isConditionOf<clang::IfStmt,
                        clang::WhileStmt,
                        clang::DoStmt,
                        clang::ForStmt,
                        clang::AbstractConditionalOperator>(parent, current))
      {
        return BooleanContext{};
      }

      return std::nullopt;
    }

    return std::nullopt;
  }

  // The optional that the use tests, or null if a template does not show it.
  clang::Expr const* optionalObject(clang::Expr const& use)
  {
    if (auto const* call = llvm::dyn_cast<clang::CXXMemberCallExpr>(&use); call != nullptr)
    {
      // has_value() can belong to a base class.
      return call->getImplicitObjectArgument()->IgnoreParenImpCasts();
    }

    if (auto const* cast = llvm::dyn_cast<clang::ExplicitCastExpr>(&use); cast != nullptr)
    {
      return cast->getSubExprAsWritten();
    }

    auto const* unary = llvm::dyn_cast<clang::UnaryOperator>(&use);
    auto const* inner =
      unary != nullptr ? llvm::dyn_cast<clang::UnaryOperator>(unary->getSubExpr()->IgnoreParenImpCasts()) : nullptr;
    return inner != nullptr ? inner->getSubExpr()->IgnoreParenImpCasts() : nullptr;
  }

  // Whether a user-defined operator could take the optional or the other operand of the operator instead of a bool.
  // Scopes, using directives and associated namespaces decide which operators it finds, so consider all of them.
  bool canOperatorAccept(clang::Expr const& use,
                         BooleanContext const& context,
                         clang::ASTContext& ast,
                         clang::tidy::aobus::LookupIndex& index)
  {
    if (context.operation == clang::OO_None || context.isUserDefined)
    {
      return context.isUserDefined;
    }

    auto const* object = optionalObject(use);
    auto const optional = object != nullptr ? object->getType() : ast.DependentTy;
    auto const* other = context.otherOperand != nullptr ? context.otherOperand->IgnoreUnlessSpelledInSource() : nullptr;
    auto const accepts = [&](clang::NamedDecl const& declaration)
    {
      auto const* function = declaration.getUnderlyingDecl()->getAsFunction();

      if (function == nullptr)
      {
        return false;
      }

      auto const parameters = function->parameters().take_back(function->getNumNonObjectParams());
      auto const canTakeOptional = [&](std::size_t index)
      { return clang::tidy::aobus::canPassArgument(optional, parameters[index]->getType()); };
      auto const canTakeOther = [&](clang::QualType parameter)
      { return other != nullptr && clang::tidy::aobus::canPassArgument(*other, parameter, ast); };

      if (auto const* method = llvm::dyn_cast<clang::CXXMethodDecl>(function); method != nullptr)
      {
        return parameters.size() == 1 && canTakeOptional(0) &&
               canTakeOther(ast.getCanonicalTagType(method->getParent()));
      }

      if (other == nullptr || parameters.size() != 2)
      {
        return parameters.size() == 1 && canTakeOptional(0);
      }

      return (canTakeOptional(0) && canTakeOther(parameters[1]->getType())) ||
             (canTakeOptional(1) && canTakeOther(parameters[0]->getType()));
    };
    auto const name = ast.DeclarationNames.getCXXOperatorName(context.operation);

    // The namespace index does not visit function bodies. A local operand can also inherit an operator.
    if (auto const* record = other != nullptr ? other->getType()->getAsCXXRecordDecl() : nullptr;
        record != nullptr && record->isLocalClass() != nullptr)
    {
      auto const hasOperator = [&](clang::CXXRecordDecl const* owner)
      { return llvm::any_of(owner->lookup(name), [&](clang::NamedDecl const* member) { return accepts(*member); }); };

      if (!record->hasDefinition() || hasOperator(record) ||
          !record->forallBases([&](clang::CXXRecordDecl const* base) { return !hasOperator(base); }))
      {
        return true;
      }
    }

    return index.hasNamespaceMember(ast, name, accepts) || index.hasTemplateFriend(ast, name, accepts) ||
           index.hasMemberOperator(ast, name, accepts);
  }

  bool hasConstantPrefix(llvm::StringRef name)
  {
    return name.size() > 1 && name.front() == 'k' && !clang::isLowercase(static_cast<unsigned char>(name[1]));
  }

  // The prefix must be a whole word: opt, optKey, opt_key and OPT_KEY, but not options.
  bool startsWithWord(llvm::StringRef name, llvm::StringRef prefix)
  {
    if (!name.starts_with_insensitive(prefix))
    {
      return false;
    }

    auto const rest = name.drop_front(prefix.size());

    if (rest.empty() || !clang::isLetter(static_cast<unsigned char>(rest.front())) ||
        !clang::isLetter(static_cast<unsigned char>(prefix.back())))
    {
      return true;
    }

    // OPTIONS is one word, but OPTLevel has two.
    return clang::isUppercase(static_cast<unsigned char>(rest.front())) &&
           (!clang::isUppercase(static_cast<unsigned char>(name[prefix.size() - 1])) ||
            (rest.size() > 1 && clang::isLowercase(static_cast<unsigned char>(rest[1]))));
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

    auto const optional = qualType(hasDeclaration(
      namedDecl(anyOf(classTemplateDecl(), classTemplateSpecializationDecl()), hasName("::std::optional"))));
    auto const isOptionalType = hasType(qualType(hasCanonicalType(optional)));

    // Before instantiation, `auto x = std::optional<T>{...}` still has type auto.
    auto const constructedOptional =
      varDecl(hasType(autoType()), hasInitializer(ignoringParenImpCasts(cxxUnresolvedConstructExpr(isOptionalType))));

    if (!_optionalPrefix.empty())
    {
      finder->addMatcher(
        declaratorDecl(anyOf(isOptionalType, constructedOptional), unless(isInstantiated()), unless(isImplicit()))
          .bind("optional_decl"),
        this);
    }

    // A temporary such as lookup(id).has_value() may need the explicit test for clarity.
    auto const optionalValue = expr(anyOf(isOptionalType, ignoringParenImpCasts(declRefExpr(to(constructedOptional)))));
    auto const namedOptional = expr(
      optionalValue,
      ignoringParenImpCasts(anyOf(declRefExpr(to(anyOf(varDecl(), bindingDecl()))), memberExpr(member(fieldDecl())))));
    auto const directCall = cxxMemberCallExpr(callee(cxxMethodDecl(hasName("has_value"))), on(namedOptional));
    auto const dependentCall = callExpr(callee(
      cxxDependentScopeMemberExpr(hasMemberName("has_value"), unless(isArrow()), hasObjectExpression(namedOptional))));
    // In bool{opt}, the braces are a separate expression.
    auto const source = expr(ignoringParenImpCasts(optionalValue));
    auto const converted = expr(anyOf(source, initListExpr(hasInit(0, source))));
    auto const cast = explicitCastExpr(anyOf(cxxStaticCastExpr(), cStyleCastExpr(), cxxFunctionalCastExpr()),
                                       hasDestinationType(booleanType()),
                                       hasSourceExpression(converted));
    auto const dependentCast =
      cxxUnresolvedConstructExpr(hasType(booleanType()), argumentCountIs(1), hasArgument(0, converted));
    auto const negation = unaryOperator(hasOperatorName("!"), hasUnaryOperand(source));
    auto const doubleNegation = unaryOperator(hasOperatorName("!"), hasUnaryOperand(ignoringParenImpCasts(negation)));
    auto const use =
      expr(anyOf(directCall, dependentCall, cast, dependentCast, doubleNegation), unless(isInTemplateInstantiation()));
    finder->addMatcher(traverse(TK_IgnoreUnlessSpelledInSource, use.bind("optional_use")), this);
  }

  void OptionalNamingAndUsageCheck::checkName(DeclaratorDecl const& decl)
  {
    if (decl.isPlaceholderVar(getLangOpts()) ||
        decl.getASTContext().getSourceManager().isInSystemHeader(decl.getLocation()) || decl.getLocation().isMacroID())
    {
      return;
    }

    StringRef name = decl.getName();

    if (name.empty() || (name == "_" && _ignoredPrefix == "_"))
    {
      return;
    }

    // The ignored prefix may itself start the optional word, as in 'O' and 'OptKey'.
    auto const matches = [this](StringRef candidate)
    {
      return startsWithWord(candidate, _optionalPrefix) ||
             (!_ignoredPrefix.empty() && candidate.consume_front(_ignoredPrefix) &&
              startsWithWord(candidate, _optionalPrefix));
    };

    if (matches(name) || (hasConstantPrefix(name) && matches(name.drop_front())))
    {
      return;
    }

    // Allow the ignored prefix before 'k' too, but not on both sides.
    if (!_ignoredPrefix.empty() && name.consume_front(_ignoredPrefix) && hasConstantPrefix(name) &&
        startsWithWord(name.drop_front(), _optionalPrefix))
    {
      return;
    }

    diag(decl.getLocation(), "std::optional %0 %1 should start with '%2' to indicate it is optional")
      << (llvm::isa<FieldDecl>(decl) ? "member" : "variable") << &decl << _optionalPrefix;
  }

  void OptionalNamingAndUsageCheck::check(MatchFinder::MatchResult const& result)
  {
    if (auto const* decl = result.Nodes.getNodeAs<DeclaratorDecl>("optional_decl"); decl != nullptr)
    {
      checkName(*decl);
      return;
    }

    auto const* use = result.Nodes.getNodeAs<Expr>("optional_use");

    if (use == nullptr)
    {
      return;
    }

    auto const& sm = *result.SourceManager;
    auto const beginLoc = use->getBeginLoc();

    if (sm.isInSystemHeader(sm.getSpellingLoc(beginLoc)) || sm.isMacroBodyExpansion(beginLoc))
    {
      return;
    }

    auto const loc = sm.getSpellingLoc(use->getExprLoc());
    auto const optContext = findBooleanContext(use, *result.Context);
    bool const isReplaceable = optContext && !canOperatorAccept(*use, *optContext, *result.Context, _lookupIndex);

    if (!llvm::isa<CallExpr>(use))
    {
      // In a template, !!opt can call a user-defined operator.
      if (llvm::isa<UnaryOperator>(use) && use->isInstantiationDependent() &&
          canOperatorAccept(*use, {.operation = OO_Exclaim}, *result.Context, _lookupIndex))
      {
        return;
      }

      diag(loc,
           "avoid %select{casting std::optional to bool|static_cast<bool> for std::optional}0; use "
           "%select{the optional directly in boolean contexts and .has_value() when materializing bool|.has_value(), "
           "because a user-defined operator could accept the optional}1")
        << llvm::isa<CXXStaticCastExpr>(use) << (optContext && !isReplaceable);
      return;
    }

    if (sm.isMacroArgExpansion(beginLoc))
    {
      // The macro can use its argument more than once. A cast in its body also accepts the optional.
      auto& macroUse = _macroArguments[loc];
      macroUse.hasBooleanContext |= isReplaceable;
      macroUse.needsBool |= !isReplaceable && (optContext || !isConvertedToBool(*use, *result.Context));
    }
    else if (isReplaceable)
    {
      suggestConversion(loc);
    }
  }

  void OptionalNamingAndUsageCheck::suggestConversion(SourceLocation loc)
  {
    diag(loc, "prefer concise boolean conversion for named optional variables and fields");
  }

  void OptionalNamingAndUsageCheck::onEndOfTranslationUnit()
  {
    for (auto const& [loc, macroUse] : _macroArguments)
    {
      if (macroUse.hasBooleanContext && !macroUse.needsBool)
      {
        suggestConversion(loc);
      }
    }

    _macroArguments.clear();
  }
} // namespace clang::tidy::aobus
