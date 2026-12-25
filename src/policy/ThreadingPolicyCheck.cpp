// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ThreadingPolicyCheck.h"

#include "support/QualifiedNames.h"
#include "support/ValueTypes.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/StmtCXX.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/OperatorKinds.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallPtrSet.h>

#include <algorithm>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    // std::thread itself, or an array or a standard container that holds threads.
    bool containsThread(QualType type, ASTContext const& context)
    {
      auto const* record = context.getBaseElementType(type)->getAsCXXRecordDecl();
      auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(record);
      return record != nullptr && (hasQualifiedName(*record, "std::thread") ||
                                   (specialization != nullptr &&
                                    llvm::any_of(standardValueArguments(specialization->getSpecializedTemplate(),
                                                                        specialization->getTemplateArgs().asArray()),
                                                 [&context](TemplateArgument const& argument)
                                                 {
                                                   return argument.getKind() == TemplateArgument::Type &&
                                                          containsThread(argument.getAsType(), context);
                                                 })));
    }

    AST_MATCHER(ValueDecl, isThreadOwner)
    {
      return !Node.getType().isNull() && containsThread(Node.getType(), Finder->getASTContext());
    }

    // Whether the type depends on std::thread: a pointer, an iterator or a wrapper such as std::reference_wrapper.
    bool containsThreadArgument(QualType type, ASTContext const& context)
    {
      type = context.getBaseElementType(type.getNonReferenceType());

      if (type->isPointerType())
      {
        return containsThreadArgument(type->getPointeeType(), context);
      }

      auto const* record = type->getAsCXXRecordDecl();
      auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(record);
      return record != nullptr &&
             (hasQualifiedName(*record, "std::thread") ||
              (specialization != nullptr && llvm::any_of(specialization->getTemplateArgs().asArray(),
                                                         [&context](TemplateArgument const& argument)
                                                         {
                                                           return argument.getKind() == TemplateArgument::Type &&
                                                                  containsThreadArgument(argument.getAsType(), context);
                                                         })));
    }

    // A function that takes or returns std::thread fixes the type of the variable. It can also receive
    // an element, an iterator or a pointer.
    class HandoverVisitor final : public RecursiveASTVisitor<HandoverVisitor>
    {
    public:
      HandoverVisitor(VarDecl const& variable, ASTContext const& context)
        : _context{context}, _sources{&variable}
      {
      }

      bool isHandedOver() const { return _isHandedOver; }

      bool VisitVarDecl(VarDecl* variable)
      {
        if (variable->hasInit() && isPartOfSource(variable->getInit()))
        {
          _sources.insert(variable);
        }

        return true;
      }

      bool VisitCXXForRangeStmt(CXXForRangeStmt* loop)
      {
        if (isPartOfSource(loop->getRangeInit()))
        {
          _sources.insert(loop->getLoopVariable());
        }

        return true;
      }

      bool VisitCallExpr(CallExpr* call)
      {
        auto const* operation = dyn_cast<CXXOperatorCallExpr>(call);
        return (operation != nullptr && isElementOperator(operation->getOperator())) ||
               tryVisitArguments(call->arguments());
      }

      bool VisitCXXConstructExpr(CXXConstructExpr* construction)
      {
        // Copying an iterator keeps it in the function.
        return (construction->getConstructor()->isCopyOrMoveConstructor() &&
                !containsThread(construction->getType(), _context)) ||
               tryVisitArguments(construction->arguments());
      }

      bool VisitInitListExpr(InitListExpr* list) { return tryVisitArguments(list->inits()); }

      bool VisitReturnStmt(ReturnStmt* statement)
      {
        return statement->getRetValue() == nullptr ||
               tryVisitArguments(ArrayRef<Stmt const*>{statement->getRetValue()});
      }

    private:
      // These operators change or read an owner, or step through its elements.
      static bool isElementOperator(OverloadedOperatorKind kind)
      {
        return llvm::is_contained(
          {
            OO_Equal,
            OO_Subscript,
            OO_Star,
            OO_Arrow,
            OO_PlusPlus,
            OO_MinusMinus,
            OO_Plus,
            OO_Minus,
            OO_PlusEqual,
            OO_MinusEqual,
            OO_EqualEqual,
            OO_ExclaimEqual,
            OO_Less,
            OO_Greater,
            OO_LessEqual,
            OO_GreaterEqual,
            OO_Spaceship,
          },
          kind);
      }

      template<class Arguments>
      bool tryVisitArguments(Arguments const& arguments)
      {
        _isHandedOver = llvm::any_of(arguments, [this](Stmt const* argument) { return isPartOfSource(argument); });
        return !_isHandedOver;
      }

      // Whether the value is a source or a part of one. A lambda or an id of a thread is neither.
      bool isPartOfSource(Stmt const* statement) const
      {
        auto const* expr = dyn_cast_or_null<Expr>(statement);

        if (expr == nullptr)
        {
          return false;
        }

        if (auto const* reference = dyn_cast<DeclRefExpr>(expr); reference != nullptr)
        {
          auto const* binding = dyn_cast<BindingDecl>(reference->getDecl());
          return _sources.contains(binding != nullptr ? binding->getDecomposedDecl() : reference->getDecl()) &&
                 containsThreadArgument(expr->getType(), _context);
        }

        bool const isMember = isa<MemberExpr>(expr) && expr->getType()->isSpecificBuiltinType(BuiltinType::BoundMember);
        return (isMember || containsThreadArgument(expr->getType(), _context)) &&
               llvm::any_of(expr->children(), [this](Stmt const* child) { return isPartOfSource(child); });
      }

      ASTContext const& _context;
      llvm::SmallPtrSet<Decl const*, 4> _sources;
      bool _isHandedOver = false;
    };

    bool isHandedOver(VarDecl const& variable, ASTContext const& context)
    {
      auto const* function = dyn_cast_or_null<FunctionDecl>(variable.getParentFunctionOrMethod());

      if (function == nullptr)
      {
        return false;
      }

      auto visitor = HandoverVisitor{variable, context};
      // RecursiveASTVisitor takes mutable nodes; this visitor only inspects them.
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
      visitor.TraverseDecl(const_cast<FunctionDecl*>(function));
      return visitor.isHandedOver();
    }

    // These types already state how threads or signal handlers share them.
    bool isSharedByDesign(QualType type)
    {
      if (auto const* record = type->getAsCXXRecordDecl();
          record != nullptr && hasAnyQualifiedName(*record, {"std::atomic", "std::atomic_flag", "std::atomic_ref"}))
      {
        return true;
      }

      while (auto const* alias = type->getAs<TypedefType>())
      {
        if (alias->getDecl()->getName() == "sig_atomic_t")
        {
          return true;
        }

        type = alias->getDecl()->getUnderlyingType();
      }

      return false;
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
    auto const enabled = [this](StringRef name) { return std::ranges::contains(_rules, name); };

    if (enabled("Jthread") && getLangOpts().CPlusPlus20)
    {
      finder->addMatcher(
        varDecl(isThreadOwner(), unless(hasAncestor(functionDecl(isDefinition(), isMain())))).bind("threadDecl"), this);
      finder->addMatcher(fieldDecl(isThreadOwner()).bind("threadDecl"), this);
    }

    if (enabled("ScopedLock") && getLangOpts().CPlusPlus17)
    {
      auto const isUniqueLockType =
        hasType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(cxxRecordDecl(hasName("::std::unique_lock"))))));
      // Only the explicit single-argument overload acquires a mutex unconditionally. A move transfers ownership.
      auto const acquire = cxxConstructExpr(argumentCountIs(1), hasDeclaration(cxxConstructorDecl(isExplicit())));
      finder->addMatcher(
        varDecl(isUniqueLockType, hasLocalStorage(), hasParent(declStmt()), hasInitializer(ignoringImplicit(acquire)))
          .bind("uniqueLock"),
        this);
    }

    if (enabled("Volatile"))
    {
      finder->addMatcher(varDecl(hasType(isVolatileQualified())).bind("volatileVar"), this);
    }
  }

  void ThreadingPolicyCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const inSource = [&result](DeclaratorDecl const* decl)
    {
      if (decl == nullptr)
      {
        return false;
      }

      auto const loc = decl->getLocation();
      static auto const kInstantiated = isInstantiated();
      return loc.isValid() && !loc.isMacroID() && !result.SourceManager->isInSystemHeader(loc) &&
             match(kInstantiated, *decl, *result.Context).empty();
    };

    if (auto const* threadDecl = result.Nodes.getNodeAs<DeclaratorDecl>("threadDecl");
        inSource(threadDecl) &&
        (!isa<VarDecl>(threadDecl) || !isHandedOver(*cast<VarDecl>(threadDecl), *result.Context)))
    {
      diag(threadDecl->getLocation(),
           "prefer std::jthread over std::thread for %0; std::jthread provides automatic joining and "
           "stop_token support")
        << threadDecl;
    }

    if (auto const* lockVar = result.Nodes.getNodeAs<VarDecl>("uniqueLock");
        inSource(lockVar) && !lockVar->isReferenced())
    {
      diag(lockVar->getLocation(),
           "prefer std::scoped_lock over std::unique_lock for %0 unless you need "
           "deferred locking, early unlock, or condition_variable integration")
        << lockVar;
    }

    if (auto const* volatileVar = result.Nodes.getNodeAs<VarDecl>("volatileVar");
        inSource(volatileVar) && !isSharedByDesign(volatileVar->getType()))
    {
      diag(volatileVar->getLocation(), "%0 is volatile; use std::atomic<> for inter-thread communication instead")
        << volatileVar;
    }
  }
} // namespace clang::tidy::aobus
