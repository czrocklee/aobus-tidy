// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ThreadingPolicyCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/DiagnosticIDs.h>
#include <clang/Basic/LLVM.h>

#include <algorithm>
#include <cstdint>

using namespace clang;

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    bool isLockTagType(QualType type)
    {
      if (type.isNull())
      {
        return false;
      }

      type = type.getNonReferenceType().getUnqualifiedType().getCanonicalType();

      if (auto const* record = type->getAsCXXRecordDecl(); record != nullptr)
      {
        if (auto const* ii = record->getIdentifier(); ii != nullptr)
        {
          StringRef const name = ii->getName();
          return (name == "defer_lock_t" || name == "try_to_lock_t" || name == "adopt_lock_t") &&
                 record->isInStdNamespace();
        }
      }

      return false;
    }

    bool hasLockTagInit(VarDecl const* lockVar)
    {
      auto const* init = lockVar->getInit();

      if (init == nullptr)
      {
        return false;
      }

      auto const* ctor = dyn_cast<CXXConstructExpr>(init->IgnoreUnlessSpelledInSource());
      return ctor != nullptr &&
             std::ranges::any_of(ctor->arguments(),
                                 [](Expr const* argument)
                                 { return isLockTagType(argument->IgnoreParenImpCasts()->getType()); });
    }

    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    struct UseFinder final : RecursiveASTVisitor<UseFinder>
    {
      VarDecl const* target{};
      bool found = false;

      bool VisitCXXMemberCallExpr(CXXMemberCallExpr* call)
      {
        auto const* method = call->getMethodDecl();

        if (method == nullptr || method->getIdentifier() == nullptr)
        {
          return true;
        }

        if (auto const name = method->getName();
            (name == "lock" || name == "unlock" || name == "try_lock" || name == "release") &&
            isTargetReference(call->getImplicitObjectArgument()))
        {
          found = true;
          return false;
        }

        return true;
      }

      bool VisitCallExpr(CallExpr* call)
      {
        for (std::uint32_t i = 0; i < call->getNumArgs(); ++i)
        {
          if (!isTargetReference(call->getArg(i)))
          {
            continue;
          }

          if (auto const* func = call->getDirectCallee();
              func != nullptr && (isConditionVariableMethod(func) || isUniqueLockParameter(func, i)))
          {
            found = true;
            return false;
          }
        }

        return true;
      }

    private:
      bool isTargetReference(Expr const* expr) const
      {
        if (expr == nullptr)
        {
          return false;
        }

        auto const* ref = dyn_cast<DeclRefExpr>(expr->IgnoreParenImpCasts());
        return ref != nullptr && ref->getDecl()->getCanonicalDecl() == target->getCanonicalDecl();
      }

      static bool isConditionVariableMethod(FunctionDecl const* func)
      {
        auto const* method = dyn_cast<CXXMethodDecl>(func);
        auto const* record = method != nullptr ? method->getParent() : nullptr;

        if (record == nullptr || record->getIdentifier() == nullptr)
        {
          return false;
        }

        auto const name = record->getName();
        return (name == "condition_variable" || name == "condition_variable_any") && record->isInStdNamespace();
      }

      static bool isUniqueLockParameter(FunctionDecl const* func, std::uint32_t argumentIndex)
      {
        if (argumentIndex >= func->getNumParams())
        {
          return false;
        }

        auto const* parameter = func->getParamDecl(argumentIndex);
        QualType const type = parameter->getType().getNonReferenceType().getUnqualifiedType().getCanonicalType();

        auto const* record = type->getAsCXXRecordDecl();
        return record != nullptr && record->getIdentifier() != nullptr && record->getName() == "unique_lock" &&
               record->isInStdNamespace();
      }
    };

    // Recognize common reasons to keep unique_lock. The visitor only tracks
    // direct uses of the variable, so a miss doesn't prove replacement is safe.
    bool needsUniqueLock(VarDecl const* lockVar)
    {
      // A unique_lock parameter represents an established lock lifetime or an
      // ownership transfer. It cannot be replaced locally with scoped_lock.
      if (isa<ParmVarDecl>(lockVar))
      {
        return true;
      }

      auto const* decl = dyn_cast_or_null<Decl>(lockVar->getParentFunctionOrMethod());
      auto const* body = decl != nullptr ? decl->getBody() : nullptr;

      if (body == nullptr)
      {
        return false;
      }

      if (hasLockTagInit(lockVar))
      {
        return true;
      }

      auto finder = UseFinder{};
      finder.target = lockVar;
      // TraverseStmt takes a mutable node, but UseFinder only reads it.
      finder.TraverseStmt(const_cast<Stmt*>(body)); // NOLINT(cppcoreguidelines-pro-type-const-cast)
      return finder.found;
    }
  } // namespace

  ThreadingPolicyCheck::ThreadingPolicyCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _rules{utils::options::parseStringList(Options.get("Rules", "Jthread;ScopedLock;Volatile"))}
  {
    for (auto const rule : _rules)
    {
      if (rule != "Jthread" && rule != "ScopedLock" && rule != "Volatile")
      {
        configurationDiag("unknown threading rule '%0'") << rule;
      }
    }
  }

  void ThreadingPolicyCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "Rules", utils::options::serializeStringList(_rules));
  }

  void ThreadingPolicyCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    auto const enabled = [this](StringRef name) { return std::ranges::contains(_rules, name); };

    if (enabled("Jthread") && getLangOpts().CPlusPlus20)
    {
      auto const isThreadType =
        hasType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(cxxRecordDecl(hasName("::std::thread"))))));
      finder->addMatcher(
        varDecl(isThreadType, unless(hasAncestor(functionDecl(isDefinition(), isMain())))).bind("threadDecl"), this);
      finder->addMatcher(fieldDecl(isThreadType).bind("threadDecl"), this);
    }

    if (enabled("ScopedLock") && getLangOpts().CPlusPlus17)
    {
      auto const isUniqueLockType =
        hasType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(cxxRecordDecl(hasName("::std::unique_lock"))))));
      finder->addMatcher(varDecl(isUniqueLockType).bind("uniqueLock"), this);
    }

    if (enabled("Volatile"))
    {
      finder->addMatcher(varDecl(hasType(isVolatileQualified())).bind("volatileVar"), this);
    }
  }

  void ThreadingPolicyCheck::check(MatchFinder::MatchResult const& result)
  {
    if (auto const* threadDecl = result.Nodes.getNodeAs<DeclaratorDecl>("threadDecl"); threadDecl != nullptr)
    {
      diag(threadDecl->getLocation(),
           "prefer std::jthread over std::thread; std::jthread provides automatic "
           "joining and stop_token support");
      diag(threadDecl->getLocation(),
           "prefer std::jthread over std::thread for %0; std::jthread provides automatic joining and "
           "stop_token "
           "support",
           DiagnosticIDs::Note)
        << threadDecl;
    }

    if (auto const* lockVar = result.Nodes.getNodeAs<VarDecl>("uniqueLock");
        lockVar != nullptr && !needsUniqueLock(lockVar))
    {
      diag(lockVar->getLocation(),
           "prefer std::scoped_lock over std::unique_lock for %0 unless you need "
           "deferred locking, early unlock, or "
           "condition_variable integration")
        << lockVar;
    }

    if (auto const* volatileVar = result.Nodes.getNodeAs<VarDecl>("volatileVar"); volatileVar != nullptr)
    {
      diag(volatileVar->getLocation(), "%0 is volatile; use std::atomic<> for inter-thread communication instead")
        << volatileVar;
    }
  }
} // namespace clang::tidy::aobus
