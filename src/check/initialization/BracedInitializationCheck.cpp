// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "BracedInitializationCheck.h"

#include "InitializationComparison.h"
#include "InitializerSyntax.h"
#include "analysis/Equivalence.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/DenseSet.h>

#include <optional>
#include <utility>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    using BraceTarget = BracedInitializationCheck::BraceTarget;

    bool isUnsafeDependentTarget(QualType type)
    {
      auto const* record = sourceKnownRecord(type);

      if (record == nullptr)
      {
        return type->isDependentType();
      }

      return !record->hasDefinition() || hasInitializerListConstructor(*record);
    }

    // Unless it is a copy, the argument could initialize the first member of an aggregate.
    bool canInitializeMember(QualType type, ParenListExpr const& arguments)
    {
      auto const* record = sourceKnownRecord(type);
      return record != nullptr && record->hasDefinition() && record->isAggregate() &&
             (arguments.getNumExprs() != 1 ||
              !ASTContext::hasSameUnqualifiedType(arguments.getExpr(0)->getType(), type));
    }

    // Let the local style check cover the whole declaration rather than also diagnosing its parentheses.
    bool isHandledByLocalStyleCheck(VarDecl const* var, Expr const* initializer)
    {
      auto const* construct = dyn_cast<CXXConstructExpr>(initializer);

      if (construct == nullptr || construct->getNumArgs() == 0 || !var->hasLocalStorage() ||
          !isa<StringLiteral>(construct->getArg(0)->IgnoreImplicit()))
      {
        return false;
      }

      auto const* record = var->getType().getCanonicalType()->getAsCXXRecordDecl();
      return record != nullptr && record->isInStdNamespace() &&
             (record->getName() == "basic_string" || record->getName() == "basic_string_view");
    }

    bool isDependent(QualType type, Expr const& initializer)
    {
      return type->isDependentType() || initializer.isTypeDependent();
    }

    // Whether to suggest braces if they turn out to do the same. The answer is final for a dependent initialization.
    bool isCandidate(QualType type, Expr const& initializer, ASTContext const& context)
    {
      return isDependent(type, initializer) ? canUseBracesInTemplate(type, initializer, context)
                                            : canSuggestBraces(type, initializer) && !canExtendTemporary(initializer);
    }

    std::optional<BraceTarget> analyzeCtorInit(CXXCtorInitializer const* init, ASTContext const& context)
    {
      auto const* member = init->getAnyMember();
      auto const* typeInfo = init->getTypeSourceInfo();

      if ((member == nullptr && typeInfo == nullptr) || init->getInit() == nullptr)
      {
        return std::nullopt;
      }

      QualType const type = member != nullptr ? member->getType() : typeInfo->getType();
      auto const* expression = init->getInit()->IgnoreImplicit();

      // A dependent initializer has no selected constructor yet. Inspect the target
      // declared in the template, not the overload chosen by one instantiation.
      if (auto const* parens = dyn_cast<ParenListExpr>(expression); parens != nullptr && isDependent(type, *parens))
      {
        if (((parens->getNumExprs() != 0 || sourceKnownRecord(type) != nullptr) && isUnsafeDependentTarget(type)) ||
            (parens->getNumExprs() != 0 && canInitializeMember(type, *parens)) ||
            needsParenthesesInTemplate(type, parens, context))
        {
          return std::nullopt;
        }
      }
      else if (type->isDependentType() ? sourceKnownRecord(type) != nullptr && isUnsafeDependentTarget(type)
                                       : !isCandidate(type, *init->getInit(), context))
      {
        return std::nullopt;
      }

      return BraceTarget{
        .node = DynTypedNode::create(*init),
        .isDependent = isDependent(type, *init->getInit()),
        .lParen = init->getLParenLoc(),
        .rParen = init->getRParenLoc(),
        .name = member != nullptr ? member->getNameAsString() : type.getAsString(context.getPrintingPolicy()),
      };
    }

    // Only a class type can select a constructor. Other casts can even change their category or be void.
    std::optional<BraceTarget> analyzeFunctionalCast(CXXFunctionalCastExpr const* cast, ASTContext const& context)
    {
      QualType const type = cast->getTypeAsWritten();

      if (cast->isListInitialization() || type->isReferenceType() || !cast->getType()->isRecordType() ||
          !isCandidate(cast->getTypeInfoAsWritten()->getType(), *cast->getSubExpr(), context))
      {
        return std::nullopt;
      }

      return BraceTarget{
        .node = DynTypedNode::create(*cast),
        .isDependent = isDependent(type, *cast->getSubExpr()),
        .lParen = cast->getLParenLoc(),
        .rParen = cast->getRParenLoc(),
        .name = cast->getType().getAsString(),
      };
    }

    std::optional<BraceTarget> analyzeTempObject(CXXTemporaryObjectExpr const* temp, ASTContext const& context)
    {
      auto const type = temp->getTypeSourceInfo()->getType();

      if (!isCandidate(type, *temp, context))
      {
        return std::nullopt;
      }

      auto const range = temp->getParenOrBraceRange();
      return BraceTarget{
        .node = DynTypedNode::create(*temp),
        .isDependent = isDependent(type, *temp),
        .lParen = range.getBegin(),
        .rParen = range.getEnd(),
        .name = temp->getConstructor()->getParent()->getNameAsString(),
      };
    }

    std::optional<BraceTarget> analyzeNewExpr(CXXNewExpr const* expression, ASTContext const& context)
    {
      auto const* initializer = expression->getInitializer();
      auto const type = expression->getAllocatedTypeSourceInfo()->getType();

      if (initializer == nullptr || expression->isArray() || !expression->getAllocatedType()->isRecordType() ||
          !isCandidate(type, *initializer, context))
      {
        return std::nullopt;
      }

      auto const range = expression->getDirectInitRange();
      return BraceTarget{
        .node = DynTypedNode::create(*expression),
        .isDependent = isDependent(type, *initializer),
        .lParen = range.getBegin(),
        .rParen = range.getEnd(),
        .name = expression->getAllocatedType().getAsString(),
      };
    }

    std::optional<BraceTarget> analyzeVarDecl(VarDecl const* var, ASTContext const& context)
    {
      // The matcher also finds the initializer of another redeclaration.
      if (!var->hasInit())
      {
        return std::nullopt;
      }

      auto const* initializer = var->getInit()->IgnoreImplicit();

      if (auto const* typeInfo = var->getTypeSourceInfo();
          typeInfo == nullptr || !var->getType()->isRecordType() || var->getInitStyle() == VarDecl::CInit ||
          var->getInitStyle() == VarDecl::ListInit || isHandledByLocalStyleCheck(var, initializer) ||
          !isCandidate(typeInfo->getType(), *var->getInit(), context))
      {
        return std::nullopt;
      }

      auto const* construct = dyn_cast<CXXConstructExpr>(initializer);
      auto range = construct != nullptr ? construct->getParenOrBraceRange() : initializer->getSourceRange();

      // In T x(T(a, b)), the elided copy leaves only T(a, b) in the AST. Diagnose x's delimiters, not T's.
      if (isa<CXXTemporaryObjectExpr>(initializer))
      {
        auto const next = [&](SourceLocation location)
        { return Lexer::findNextToken(location, context.getSourceManager(), context.getLangOpts()); };
        auto const optOpen = next(var->getLocation());
        auto const optClose = next(initializer->getEndLoc());

        if (!optOpen || !optClose || !optOpen->is(tok::l_paren) || !optClose->is(tok::r_paren))
        {
          return std::nullopt;
        }

        range = {optOpen->getLocation(), optClose->getLocation()};
      }

      return BraceTarget{
        .node = DynTypedNode::create(*var),
        .isDependent = isDependent(var->getType(), *var->getInit()),
        .lParen = range.getBegin(),
        .rParen = range.getEnd(),
        .name = var->getNameAsString(),
      };
    }

    // The caller may not control both delimiters when a macro supplies one of them.
    bool hasWrittenParentheses(BraceTarget const& target, SourceManager const& sm, LangOptions const& languageOptions)
    {
      auto opening = Token{};
      return target.lParen.isValid() && target.rParen.isValid() && !target.lParen.isMacroID() &&
             !target.rParen.isMacroID() && !Lexer::getRawToken(target.lParen, opening, sm, languageOptions) &&
             opening.is(tok::l_paren);
    }
  } // namespace

  void BracedInitializationCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(
      cxxConstructorDecl(forEachConstructorInitializer(cxxCtorInitializer(isWritten()).bind("ctor_init"))).bind("ctor"),
      this);

    // A safe instantiation of T(a, b) says nothing about the other choices of T.
    auto const inSource = unless(isInTemplateInstantiation());
    finder->addMatcher(cxxTemporaryObjectExpr(unless(isListInitialization()), inSource).bind("temp_obj"), this);
    finder->addMatcher(cxxFunctionalCastExpr(inSource).bind("func_cast"), this);
    finder->addMatcher(cxxNewExpr(inSource).bind("new_expr"), this);
    finder->addMatcher(
      varDecl(unless(isImplicit()), unless(parmVarDecl()), hasInitializer(expr()), unless(isInstantiated()))
        .bind("var_decl"),
      this);
  }

  void BracedInitializationCheck::check(MatchFinder::MatchResult const& result)
  {
    _context = result.Context;
    auto optTarget = std::optional<BraceTarget>{};

    if (auto const* init = result.Nodes.getNodeAs<CXXCtorInitializer>("ctor_init"); init != nullptr)
    {
      if (result.Nodes.getNodeAs<CXXConstructorDecl>("ctor")->getTemplateInstantiationPattern() != nullptr)
      {
        _instantiations.push_back({.node = DynTypedNode::create(*init), .lParen = init->getLParenLoc()});
        return;
      }

      optTarget = analyzeCtorInit(init, *result.Context);
    }
    else if (auto const* cast = result.Nodes.getNodeAs<CXXFunctionalCastExpr>("func_cast"); cast != nullptr)
    {
      optTarget = analyzeFunctionalCast(cast, *result.Context);
    }
    else if (auto const* temp = result.Nodes.getNodeAs<CXXTemporaryObjectExpr>("temp_obj"); temp != nullptr)
    {
      optTarget = analyzeTempObject(temp, *result.Context);
    }
    else if (auto const* allocation = result.Nodes.getNodeAs<CXXNewExpr>("new_expr"); allocation != nullptr)
    {
      optTarget = analyzeNewExpr(allocation, *result.Context);
    }
    else if (auto const* var = result.Nodes.getNodeAs<VarDecl>("var_decl"); var != nullptr)
    {
      optTarget = analyzeVarDecl(var, *result.Context);
    }

    if (optTarget && hasWrittenParentheses(*optTarget, *result.SourceManager, getLangOpts()))
    {
      _targets.push_back(*std::move(optTarget));
    }
  }

  void BracedInitializationCheck::onEndOfTranslationUnit()
  {
    auto const wouldChange = [this](BraceTarget const& target)
    { return compareInitialization(target.node, InitializationForm::Braces, *_context) != Equivalence::Same; };

    auto parentheses = llvm::SmallDenseSet<SourceLocation, 16>{};

    for (auto const& target : _targets)
    {
      parentheses.insert(target.lParen);
    }

    for (auto const& instantiation : _instantiations)
    {
      if (parentheses.contains(instantiation.lParen) && wouldChange(instantiation))
      {
        parentheses.erase(instantiation.lParen);
      }
    }

    for (auto const& target : _targets)
    {
      if (parentheses.contains(target.lParen) && (target.isDependent || !wouldChange(target)))
      {
        diag(target.lParen, "use brace initialization '%0{...}' instead of parentheses") << target.name;
      }
    }

    _targets.clear();
    _instantiations.clear();
  }
} // namespace clang::tidy::aobus
