// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "AsyncFunctionNamingCheck.h"

#include "FunctionNaming.h"
#include "analysis/LookupIndex.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/DenseMap.h>

#include <algorithm>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    using ReturnValues = llvm::SmallDenseMap<SourceLocation, Expr const*, 4>;

    Expr const* deducedValue(Expr const& value)
    {
      auto const* written = value.IgnoreUnlessSpelledInSource()->IgnoreParens();
      auto const* reference = dyn_cast<DeclRefExpr>(written);
      auto const* local = reference != nullptr ? dyn_cast<VarDecl>(reference->getDecl()) : nullptr;

      if (local != nullptr && local->isLocalVarDecl() && local->hasInit() && local->getTypeSourceInfo() != nullptr &&
          local->getTypeSourceInfo()->getType()->getContainedAutoType() != nullptr)
      {
        return local->getInit()->IgnoreUnlessSpelledInSource()->IgnoreParens();
      }

      return written;
    }

    void collectReturns(Stmt const* statement, ReturnValues& values)
    {
      // Do not enter lambda bodies or local class methods.
      if (statement == nullptr || isa<Expr, DeclStmt>(statement))
      {
        return;
      }

      if (auto const* returned = dyn_cast<ReturnStmt>(statement); returned != nullptr)
      {
        if (auto const* value = returned->getRetValue(); value != nullptr)
        {
          values.try_emplace(returned->getReturnLoc(), deducedValue(*value));
        }

        return;
      }

      for (Stmt const* child : statement->children())
      {
        collectReturns(child, values);
      }
    }

    bool isTaskFactoryCall(Expr const& source,
                           Expr const& instantiated,
                           ArrayRef<StringRef> taskTypes,
                           LookupIndex& index)
    {
      auto const* call = dyn_cast<CallExpr>(&source);
      auto const* resolved = dyn_cast<CallExpr>(&instantiated);
      auto const* target = resolved != nullptr ? resolved->getDirectCallee() : nullptr;

      if (call == nullptr || target == nullptr)
      {
        return false;
      }

      // A callable parameter, an overload found only by ADL or an overload set that also has functions with other
      // results is not a source contract.
      auto const& callee = function_naming::sourceFunctionDeclaration(*target);
      auto const candidates = function_naming::callCandidates(*call);
      return std::ranges::any_of(candidates.functions,
                                 [&callee](FunctionDecl const* function)
                                 { return function->getCanonicalDecl() == &callee; }) &&
             candidates.hasMatchingReturns(*call,
                                           index,
                                           [taskTypes](QualType type)
                                           { return !function_naming::matchedTypeName(type, taskTypes).empty(); });
    }

    bool hasTaskContract(FunctionDecl const& source,
                         FunctionDecl const& function,
                         ArrayRef<StringRef> taskTypes,
                         LookupIndex& index)
    {
      if (QualType const type = source.getReturnType();
          !source.isDependentContext() || type->getContainedAutoType() == nullptr)
      {
        return !function_naming::matchedTypeName(type, taskTypes).empty();
      }

      if (function_naming::matchedTypeName(function.getReturnType(), taskTypes).empty())
      {
        return false;
      }

      // Pair only active returns: a discarded if constexpr branch cannot prove that
      // an identity branch instantiated with a task has a task contract.
      auto patterns = ReturnValues{};
      auto instances = ReturnValues{};
      collectReturns(source.getBody(), patterns);
      collectReturns(function.getBody(), instances);

      return std::ranges::any_of(instances,
                                 [&patterns, taskTypes, &index](auto const& entry)
                                 {
                                   auto const& [location, value] = entry;
                                   auto const* pattern = patterns.lookup(location);
                                   return pattern != nullptr &&
                                          (!function_naming::matchedTypeName(pattern->getType(), taskTypes).empty() ||
                                           isTaskFactoryCall(*pattern, *value, taskTypes, index));
                                 });
    }
  } // namespace

  AsyncFunctionNamingCheck::AsyncFunctionNamingCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _taskTypes{utils::options::parseStringList(Options.get("TaskTypes", "std::future;std::shared_future"))}
    , _suffix{Options.get("Suffix", "Async")}
  {
  }

  void AsyncFunctionNamingCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "TaskTypes", utils::options::serializeStringList(_taskTypes));
    Options.store(options, "Suffix", _suffix);
  }

  void AsyncFunctionNamingCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    if (!_taskTypes.empty() && !_suffix.empty())
    {
      finder->addMatcher(functionDecl(unless(isExpansionInSystemHeader())).bind("function"), this);
    }
  }

  void AsyncFunctionNamingCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* function = result.Nodes.getNodeAs<FunctionDecl>("function");

    if (function == nullptr || result.SourceManager == nullptr)
    {
      return;
    }

    FunctionDecl const& source = function_naming::sourceFunctionDeclaration(*function);

    if (!function_naming::isProjectOwnedNamedFunction(source, *result.SourceManager) ||
        source.getName().ends_with(_suffix) || _diagnosedFunctions.contains(&source))
    {
      return;
    }

    if (!hasTaskContract(source, *function, _taskTypes, _lookupIndex) ||
        function_naming::hasRequiredName(source, *result.SourceManager))
    {
      return;
    }

    _diagnosedFunctions.insert(&source);
    diag(source.getLocation(), "Task-returning function '%0' must end with '%1'") << source.getName() << _suffix;
  }
} // namespace clang::tidy::aobus
