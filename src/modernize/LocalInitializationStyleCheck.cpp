// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "LocalInitializationStyleCheck.h"

#include "InitializationHelpers.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/StmtCXX.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/StringRef.h>

#include <cstdint>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    bool isPrimitiveType(QualType type)
    {
      type = type.getCanonicalType();

      if (type->isPointerType() || type->isReferenceType())
      {
        return true;
      }

      // Clang counts complete unscoped enums as arithmetic; our style treats all enums alike.
      return !type->isEnumeralType() &&
             (type->isArithmeticType() || type->isAnyCharacterType() || type->isNullPtrType());
    }

    StringRef literalSuffix(CXXRecordDecl const* record)
    {
      auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(record);

      if (specialization == nullptr || !record->isInStdNamespace())
      {
        return {};
      }

      bool const isString = record->getName() == "basic_string";

      if (!isString && record->getName() != "basic_string_view")
      {
        return {};
      }

      auto const& arguments = specialization->getTemplateArgs();
      auto const isStandardArgument = [&arguments](std::uint32_t index, StringRef name)
      {
        if (index >= arguments.size() || arguments[index].getKind() != TemplateArgument::Type)
        {
          return false;
        }

        auto const* argument = sourceKnownRecord(arguments[index].getAsType());
        return argument != nullptr && argument->isInStdNamespace() && argument->getName() == name;
      };

      if (!isStandardArgument(1, "char_traits") || (isString && !isStandardArgument(2, "allocator")))
      {
        return {};
      }

      return isString ? "s" : "sv";
    }

    bool hasStringLiteralArgument(Expr const* init)
    {
      if (init == nullptr)
      {
        return false;
      }

      if (auto const* ctor = dyn_cast<CXXConstructExpr>(init->IgnoreImplicit());
          ctor != nullptr && ctor->getNumArgs() > 0)
      {
        auto const* literal = dyn_cast<StringLiteral>(ctor->getArg(0)->IgnoreImplicit());

        if (literal == nullptr || (ctor->getNumArgs() > 1 && !ctor->getArg(1)->isDefaultArgument()))
        {
          return false;
        }

        // The pointer constructor stops at the first NUL, but a literal suffix keeps every code unit.
        for (std::uint32_t i = 0; i < literal->getLength(); ++i)
        {
          if (literal->getCodeUnit(i) == 0)
          {
            return false;
          }
        }

        return true;
      }

      return false;
    }

    bool hasAutoTypeSpelling(VarDecl const* var)
    {
      auto const* typeInfo = var->getTypeSourceInfo();
      return typeInfo != nullptr && !typeInfo->getTypeLoc().getContainedAutoTypeLoc().isNull();
    }

    bool hasIndependentEnumType(VarDecl const& var, ASTContext& context)
    {
      // Keep volatile locals (including aliases) and shared declarations outside the style rule.
      if (var.getType().isVolatileQualified())
      {
        return false;
      }

      auto const parents = context.getParents(var);
      auto const* statement = parents.size() == 1 ? parents[0].get<DeclStmt>() : nullptr;
      return statement != nullptr && statement->isSingleDecl();
    }

    bool hasWrittenCallParens(VarDecl const& var, ASTContext const& context)
    {
      // The direct-initializer's parentheses aren't represented on its enumerator expression.
      auto const& source = context.getSourceManager();
      auto const& language = context.getLangOpts();
      auto const range = var.getInit()->getSourceRange();

      // Raw token navigation needs file locations, not macro expansion locations.
      if (range.isInvalid() || !range.getBegin().isFileID() || !range.getEnd().isFileID())
      {
        return false;
      }

      auto const optOpen = Lexer::findPreviousToken(range.getBegin(), source, language, false);
      auto const optClose = Lexer::findNextToken(range.getEnd(), source, language);
      return optOpen && optOpen->is(tok::l_paren) && optClose && optClose->is(tok::r_paren);
    }

    StringRef classifyEnumInitializer(Expr const* expression, QualType enumType, bool repeatsType, bool explicitList)
    {
      for (;;)
      {
        expression = expression->IgnoreParenImpCasts();

        if (expression->getBeginLoc().isMacroID() || expression->getEndLoc().isMacroID() ||
            expression->isInstantiationDependent())
        {
          return {};
        }

        if (auto const* cast = dyn_cast<CXXFunctionalCastExpr>(expression); cast != nullptr)
        {
          if (cast->getLParenLoc().isMacroID() || !ASTContext::hasSameUnqualifiedType(enumType, cast->getType()))
          {
            return {};
          }

          repeatsType = true;
          expression = cast->getSubExpr();
          continue;
        }

        if (auto const* list = dyn_cast<InitListExpr>(expression); list != nullptr && list->getNumInits() == 1)
        {
          expression = list->getInit(0);
          continue;
        }

        break;
      }

      if (auto const* reference = dyn_cast<DeclRefExpr>(expression);
          repeatsType && reference != nullptr && isa<EnumConstantDecl>(reference->getDecl()) &&
          ASTContext::hasSameUnqualifiedType(enumType, reference->getType()))
      {
        return "redundant initialization from a same-type enumerator";
      }

      // An explicitly typed list still follows the non-primitive local rule (e.g. std::byte b{0xff}).
      return explicitList ? "for a braced enum local, prefer auto with the enum type on the initializer" : "";
    }

    StringRef enumInitializationViolation(VarDecl const& var, Expr const* init, ASTContext& context)
    {
      if (init == nullptr || !context.getLangOpts().CPlusPlus || var.getTypeSourceInfo() == nullptr)
      {
        return {};
      }

      auto const typeLoc = var.getTypeSourceInfo()->getTypeLoc();
      auto const autoLoc = typeLoc.getContainedAutoTypeLoc();
      auto const* expression = init->IgnoreParenImpCasts();

      if (typeLoc.getBeginLoc().isMacroID() || (!autoLoc.isNull() && autoLoc.isDecltypeAuto()))
      {
        return {};
      }

      bool const explicitType = autoLoc.isNull();
      bool const callInit = var.getInitStyle() == VarDecl::CallInit;

      if (callInit && !hasWrittenCallParens(var, context))
      {
        return {};
      }

      bool const explicitList = explicitType && isa<InitListExpr>(expression);
      bool const repeatsType = explicitList || (explicitType && callInit);
      auto const message = classifyEnumInitializer(expression, var.getType(), repeatsType, explicitList);

      if (message.empty() || (explicitType && !hasIndependentEnumType(var, context)))
      {
        return {};
      }

      return message;
    }

    bool isPrimitiveFunctionalCastInitializer(Expr const* init)
    {
      auto const* clean = init == nullptr ? nullptr : init->IgnoreParenImpCasts();

      if (auto const* functionalCast = dyn_cast_or_null<CXXFunctionalCastExpr>(clean); functionalCast != nullptr)
      {
        auto const* typeInfo = functionalCast->getTypeInfoAsWritten();
        return typeInfo != nullptr && typeInfo->getType()->isArithmeticType();
      }

      // A dependent argument can leave a source-fixed arithmetic conversion unresolved.
      if (auto const* unresolved = dyn_cast_or_null<CXXUnresolvedConstructExpr>(clean); unresolved != nullptr)
      {
        return unresolved->getTypeAsWritten()->isArithmeticType();
      }

      return false;
    }

    bool isPrimitiveLiteralInitializer(Expr const* init)
    {
      auto const* clean = init == nullptr ? nullptr : init->IgnoreParenImpCasts();

      if (clean == nullptr)
      {
        return false;
      }

      if (auto const* unary = dyn_cast<UnaryOperator>(clean);
          unary != nullptr && (unary->getOpcode() == UO_Plus || unary->getOpcode() == UO_Minus))
      {
        return isPrimitiveLiteralInitializer(unary->getSubExpr());
      }

      return isa<IntegerLiteral, FloatingLiteral, CXXBoolLiteralExpr, CharacterLiteral>(clean);
    }

    bool shouldDiagnosePrimitiveAutoInitializer(Expr const* init)
    {
      auto const* expression = init == nullptr ? nullptr : init->IgnoreParenImpCasts();

      // Direct-list auto deduction wraps the whole initializer in a one-element list.
      if (auto const* list = dyn_cast_or_null<InitListExpr>(expression); list != nullptr && list->getNumInits() == 1)
      {
        expression = list->getInit(0);
      }

      return isPrimitiveFunctionalCastInitializer(expression) || isPrimitiveLiteralInitializer(expression);
    }
  } // namespace

  void LocalInitializationStyleCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    // Before overload resolution, a dependent record's direct initializer can be
    // a ParenListExpr. A factory call, by contrast, already supplies the type.
    auto const hasBadInit =
      anyOf(hasInitializer(ignoringImplicit(cxxConstructExpr().bind("init"))),
            hasInitializer(ignoringImplicit(initListExpr().bind("init"))),
            hasInitializer(ignoringImplicit(parenListExpr().bind("init"))),
            allOf(hasType(qualType(hasCanonicalType(enumType()))),
                  hasInitializer(ignoringParenImpCasts(
                    expr(anyOf(cxxFunctionalCastExpr(), declRefExpr(to(enumConstantDecl())))).bind("init")))),
            unless(hasInitializer(expr())));

    auto const primitiveValue = qualType(unless(hasCanonicalType(enumType())),
                                         anyOf(isInteger(), booleanType(), realFloatingPointType(), isAnyCharacter()));

    finder->addMatcher(
      varDecl(unless(parmVarDecl()), unless(isImplicit()), unless(hasType(primitiveValue)), hasBadInit).bind("var"),
      this);

    // Implicit coroutine parameter copies point at a coroutine keyword, not a
    // declaration whose initialization style the author can change.
    finder->addMatcher(
      varDecl(unless(parmVarDecl()), unless(isImplicit()), hasType(primitiveValue), hasInitializer(expr().bind("init")))
        .bind("var"),
      this);
  }

  namespace
  {
    bool isInsideForRangeOrLambda(DynTypedNode node, ASTContext* context)
    {
      for (;;)
      {
        auto const parents = context->getParents(node);

        if (parents.empty())
        {
          break;
        }

        node = parents[0];

        if (node.get<CompoundStmt>() != nullptr)
        {
          break;
        }

        if ((node.get<CXXForRangeStmt>() != nullptr) || (node.get<LambdaExpr>() != nullptr))
        {
          return true;
        }

        if (node.get<TranslationUnitDecl>() != nullptr)
        {
          break;
        }
      }

      return false;
    }

    bool isEligibleLocalVar(VarDecl const* var, SourceManager const& sm)
    {
      if (var == nullptr || !var->hasLocalStorage() || var->isStaticLocal())
      {
        return false;
      }

      if (QualType const type = var->getType();
          type->isUndeducedType() || (type->isDependentType() && sourceKnownRecord(type) == nullptr))
      {
        return false;
      }

      SourceLocation const loc = var->getLocation();
      return loc.isValid() && !loc.isMacroID() && !sm.isInSystemHeader(loc);
    }

    // A namespace-scope variable, static data member, or static local. Only the
    // primitive rules apply to it; non-primitive style remains local-only.
    bool isEligibleStaticVar(VarDecl const* var, SourceManager const& sm)
    {
      if (var == nullptr || var->hasLocalStorage() || !isPrimitiveType(var->getType()))
      {
        return false;
      }

      if (QualType const type = var->getType(); type->isUndeducedType() || type->isDependentType())
      {
        return false;
      }

      SourceLocation const loc = var->getLocation();
      return loc.isValid() && !loc.isMacroID() && !sm.isInSystemHeader(loc);
    }

    struct InitInfo final
    {
      bool isListInit{false};
      bool isEmptyInit{false};
      bool shouldSkip{false};
    };

    InitInfo analyzeInitialization(Expr const* init, QualType type)
    {
      auto info = InitInfo{};

      if (init == nullptr)
      {
        info.isEmptyInit = true;
        return info;
      }

      if (auto const* ctorExpr = dyn_cast<CXXConstructExpr>(init->IgnoreImplicit()); ctorExpr != nullptr)
      {
        if (ctorExpr->getNumArgs() == 1 && ctorExpr->getArg(0)->getType()->isNullPtrType())
        {
          info.shouldSkip = true;
          return info;
        }

        if (auto const* ctorDecl = ctorExpr->getConstructor(); ctorDecl != nullptr)
        {
          if (auto const* record = ctorDecl->getParent(); record != nullptr && record->isLambda())
          {
            info.shouldSkip = true;
            return info;
          }
        }

        info.isListInit = ctorExpr->isListInitialization();
        info.isEmptyInit = ctorExpr->getNumArgs() == 0 || ctorExpr->getArg(0)->isDefaultArgument();
      }
      else if (auto const* list = dyn_cast<InitListExpr>(init->IgnoreImplicit()); list != nullptr)
      {
        info.isListInit = true;
        info.isEmptyInit = list->getNumInits() == 0;
        info.shouldSkip =
          type->isDependentType() && list->getNumInits() == 1 && list->getInit(0)->getType()->isNullPtrType();
      }
      else if (auto const* parens = dyn_cast<ParenListExpr>(init->IgnoreImplicit()); parens != nullptr)
      {
        info.isEmptyInit = parens->getNumExprs() == 0;
        info.shouldSkip =
          type->isDependentType() && parens->getNumExprs() == 1 && parens->getExpr(0)->getType()->isNullPtrType();
      }

      return info;
    }
  } // namespace

  void LocalInitializationStyleCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const* var = result.Nodes.getNodeAs<VarDecl>("var");
    auto const* init = result.Nodes.getNodeAs<Expr>("init");

    bool const local = isEligibleLocalVar(var, sm);

    if (!local && !isEligibleStaticVar(var, sm))
    {
      return;
    }

    // Build the TU-wide parent map only for a possible violation. A dependent
    // T{1} must not acquire a primitive rule from one of its instantiations.
    auto const isSourceDeclaration = [&]
    {
      static auto const kInstantiated = ast_matchers::isInstantiated();
      return ast_matchers::match(kInstantiated, *var, *result.Context).empty() &&
             (!local || !isInsideForRangeOrLambda(DynTypedNode::create(*var), result.Context));
    };

    SourceLocation const loc = var->getLocation();
    QualType const varType = var->getType();
    bool const hasAuto = hasAutoTypeSpelling(var);

    if (varType->isEnumeralType())
    {
      if (auto const message = enumInitializationViolation(*var, init, *result.Context);
          !message.empty() && isSourceDeclaration())
      {
        diag(loc, message);
      }

      return;
    }

    if (bool const primitive = isPrimitiveType(varType); !primitive)
    {
      if (hasAuto)
      {
        return;
      }

      auto const info = analyzeInitialization(init, varType);

      if (info.shouldSkip || !isSourceDeclaration())
      {
        return;
      }

      auto const* record = sourceKnownRecord(varType);

      if (auto const suffix = literalSuffix(record); !suffix.empty() && hasStringLiteralArgument(init))
      {
        diag(loc, "prefer standard literals 'auto %0 = \"...\"%1' over explicit string construction")
          << var->getName() << suffix;
      }
      else if (!info.isListInit && !info.isEmptyInit && record != nullptr && hasInitializerListConstructor(*record))
      {
        diag(loc, "use 'auto %0 = Type(...)' for container initialization to avoid ambiguity") << var->getName();
      }
      else
      {
        diag(loc, "use 'auto %0 = Type{...}' instead of explicit type initialization") << var->getName();
      }
    }
    else if (hasAuto)
    {
      if (varType->isArithmeticType() && shouldDiagnosePrimitiveAutoInitializer(init) && isSourceDeclaration())
      {
        diag(loc, "primitive type should use an explicit type instead of auto");
      }
    }
    else if ((local || init != nullptr) && var->getInitStyle() != VarDecl::CInit && isSourceDeclaration())
    {
      diag(loc, "primitive type should use assignment-style initialization 'Type %0 = ...'") << var->getName();
    }
  }
} // namespace clang::tidy::aobus
