// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "BoolFunctionNamingCheck.h"

#include "FunctionNamingHelpers.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/Specifiers.h>

#include <algorithm>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    FunctionDecl const& boolSourceDeclaration(FunctionDecl const& function)
    {
      // An explicitly written specialization owns its contract independently.
      if (function.getTemplateSpecializationKind() == TSK_ExplicitSpecialization)
      {
        return *function.getCanonicalDecl();
      }

      return function_naming::sourceFunctionDeclaration(function);
    }

    bool hasSourceBoolExpression(Expr const* expression)
    {
      if (expression == nullptr)
      {
        return false;
      }

      if (expression->getType()->isBooleanType())
      {
        return true;
      }

      auto const* call = dyn_cast<CallExpr>(expression->IgnoreParenImpCasts());
      auto const* lookup =
        call == nullptr ? nullptr : dyn_cast<UnresolvedLookupExpr>(call->getCallee()->IgnoreParenImpCasts());

      // Only source lookup with no ADL can fix the complete candidate set.
      // Dependent operators and arbitrary callable parameters are not proof.
      return lookup != nullptr && !lookup->requiresADL() && lookup->decls_begin() != lookup->decls_end() &&
             std::ranges::all_of(lookup->decls(),
                                 [](NamedDecl const* declaration)
                                 {
                                   auto const* function = declaration->getUnderlyingDecl()->getAsFunction();
                                   return function != nullptr &&
                                          boolSourceDeclaration(*function).getReturnType()->isBooleanType();
                                 });
    }

    bool hasOnlyBoolReturns(Stmt const* statement, bool& hasReturn)
    {
      if (statement == nullptr || isa<LambdaExpr>(statement))
      {
        // Lambda bodies belong to another function; Stmt children do not enter
        // local class method declarations either.
        return true;
      }

      if (auto const* returned = dyn_cast<ReturnStmt>(statement); returned != nullptr)
      {
        hasReturn = true;
        return hasSourceBoolExpression(returned->getRetValue());
      }

      // Inspect both source branches of if constexpr, not a selected instantiation.
      return std::ranges::all_of(
        statement->children(), [&hasReturn](Stmt const* child) { return hasOnlyBoolReturns(child, hasReturn); });
    }

    bool hasSourceBoolContract(FunctionDecl const& function)
    {
      if (function.getReturnType()->isBooleanType())
      {
        return true;
      }

      auto const* returnType = function.getReturnType()->getAs<AutoType>();

      if (returnType == nullptr || returnType->isDecltypeAuto())
      {
        return false;
      }

      bool hasReturn = false;
      return hasOnlyBoolReturns(function.getBody(), hasReturn) && hasReturn;
    }

    bool hasWordPrefix(StringRef name, StringRef prefix)
    {
      bool const matchesInitial =
        !name.empty() && (name.front() == prefix.front() || name.front() == toUppercase(prefix.front()));

      if (!matchesInitial || !name.drop_front().starts_with(prefix.drop_front()))
      {
        return false;
      }

      if (name.size() == prefix.size())
      {
        return true;
      }

      unsigned char const boundary = static_cast<unsigned char>(name[prefix.size()]);
      return name[prefix.size()] == '_' || isUppercase(boundary) || isDigit(boundary);
    }
  } // namespace

  BoolFunctionNamingCheck::BoolFunctionNamingCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _prefixes{
        utils::options::parseStringList(Options.get("Prefixes",
                    "is;was;has;can;should;supports;needs;matches;accepts;covers;try;contains;startsWith;endsWith")),
      }
    , _allowedNames{
        utils::options::parseStringList(Options.get("AllowedNames", "empty;compare_exchange_strong;compare_exchange_weak")),
      }
  {
  }

  void BoolFunctionNamingCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "Prefixes", utils::options::serializeStringList(_prefixes));
    Options.store(options, "AllowedNames", utils::options::serializeStringList(_allowedNames));
  }

  void BoolFunctionNamingCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(functionDecl().bind("function"), this);
  }

  void BoolFunctionNamingCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* function = result.Nodes.getNodeAs<FunctionDecl>("function");

    if (function == nullptr || result.SourceManager == nullptr)
    {
      return;
    }

    FunctionDecl const& sourceFunction = boolSourceDeclaration(*function);

    if (!function_naming::isProjectOwnedNamedFunction(sourceFunction, *result.SourceManager) ||
        _diagnosedFunctions.contains(&sourceFunction) ||
        std::ranges::contains(_allowedNames, sourceFunction.getName()) ||
        std::ranges::any_of(_prefixes,
                            [&](StringRef prefix)
                            { return !prefix.empty() && hasWordPrefix(sourceFunction.getName(), prefix); }) ||
        !hasSourceBoolContract(sourceFunction) ||
        function_naming::isFrameworkRequiredFunction(sourceFunction, *result.SourceManager) ||
        (&sourceFunction != function && function_naming::isFrameworkRequiredFunction(*function, *result.SourceManager)))
    {
      return;
    }

    _diagnosedFunctions.insert(&sourceFunction);
    diag(sourceFunction.getLocation(),
         "source-fixed bool function '%0' must use a configured predicate prefix or allowed name")
      << sourceFunction.getName();
  }
} // namespace clang::tidy::aobus
