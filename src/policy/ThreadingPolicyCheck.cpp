// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ThreadingPolicyCheck.h"

#include "semantics/TypeTraits.h"
#include "support/ClassFinder.h"
#include "support/Conversions.h"
#include "support/Declarations.h"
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
#include <clang/AST/LambdaCapture.h>
#include <clang/AST/OperationKinds.h>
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
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/EquivalenceClasses.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/SmallVectorExtras.h>

#include <algorithm>
#include <cstddef>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    // Whether a type is std::thread or contains it. Nested types can share their arguments, as in pair<T, T>, so this
    // remembers the types that it has seen.
    class ThreadFinder final
    {
    public:
      explicit ThreadFinder(ASTContext const& context)
        : _context{context}
      {
      }

      // std::thread itself, or an array or a standard container that holds threads.
      bool isOwner(QualType type)
      {
        auto const* record = _context.getBaseElementType(type)->getAsCXXRecordDecl();
        return record != nullptr && (hasQualifiedName(*record, "std::thread") ||
                                     (_visited.insert(record).second &&
                                      llvm::any_of(typeArguments(standardValueArguments(record)),
                                                   [this](QualType argument) { return isOwner(argument); })));
      }

      // Any type that depends on std::thread: a pointer, an iterator or a wrapper such as std::reference_wrapper.
      bool isRelated(QualType type)
      {
        type = _context.getBaseElementType(type.getNonReferenceType());

        while (type->isPointerType())
        {
          type = _context.getBaseElementType(type->getPointeeType());
        }

        auto const* record = type->getAsCXXRecordDecl();
        auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(record);
        return record != nullptr && (hasQualifiedName(*record, "std::thread") ||
                                     (specialization != nullptr && _visited.insert(record).second &&
                                      llvm::any_of(typeArguments(specialization->getTemplateArgs().asArray()),
                                                   [this](QualType argument) { return isRelated(argument); })));
      }

    private:
      static ArrayRef<TemplateArgument> standardValueArguments(CXXRecordDecl const* record)
      {
        auto const* specialization = dyn_cast<ClassTemplateSpecializationDecl>(record);
        return specialization != nullptr ? aobus::standardValueArguments(specialization->getSpecializedTemplate(),
                                                                         specialization->getTemplateArgs().asArray())
                                         : ArrayRef<TemplateArgument>{};
      }

      ASTContext const& _context;
      llvm::SmallPtrSet<CXXRecordDecl const*, 8> _visited;
    };

    bool containsThread(QualType type, ASTContext const& context)
    {
      return ThreadFinder{context}.isOwner(type);
    }

    bool containsThreadArgument(QualType type, ASTContext const& context)
    {
      return ThreadFinder{context}.isRelated(type);
    }

    AST_MATCHER(ValueDecl, isThreadOwner)
    {
      return !Node.getType().isNull() && containsThread(Node.getType(), Finder->getASTContext());
    }

    QualType stopTokenType(ASTContext const& context)
    {
      for (auto const* scope : context.getTranslationUnitDecl()->lookup(&context.Idents.get("std")))
      {
        auto const* space = dyn_cast<NamespaceDecl>(scope);

        for (auto const* found :
             space != nullptr ? space->lookup(&context.Idents.get("stop_token")) : DeclContextLookupResult{})
        {
          if (auto const* record = dyn_cast<CXXRecordDecl>(found); record != nullptr)
          {
            return QualType{context.getCanonicalTagType(record)};
          }
        }
      }

      return context.DependentTy;
    }

    bool isStdTrait(StringRef name, CXXRecordDecl const& record)
    {
      auto const& context = record.getASTContext();
      // Assume the exception if Clang cannot tell.
      return evaluateStandardTrait(name, QualType{context.getCanonicalTagType(&record)}, context).value_or(true);
    }

    // The result of std::bind accepts any argument, but only uses it for a placeholder. The program can define its own
    // placeholders and nested bind expressions.
    bool canIgnoreArguments(QualType callable)
    {
      if (auto const* record = callable->getAsCXXRecordDecl();
          record == nullptr || !isFromStd(*record) || !isStdTrait("is_bind_expression", *record))
      {
        return false;
      }

      bool isIgnored = true;
      auto const inspect = [&](CXXRecordDecl const& part, bool /*isPointee*/)
      {
        isIgnored = isIgnored && !isStdTrait("is_placeholder", part) &&
                    (isFromStd(part) || !isStdTrait("is_bind_expression", part));
      };
      ClassFinder{inspect}.visit(callable);
      return isIgnored;
    }

    QualType decayedType(QualType type, ASTContext const& context)
    {
      return context.getSignatureParameterType(type.getNonReferenceType());
    }

    SmallVector<QualType, 4> decayedTypes(ArrayRef<QualType> types, ASTContext const& context)
    {
      return llvm::map_to_vector<4>(types, [&](QualType type) { return decayedType(type, context); });
    }

    // The types that a thread stores for the arguments.
    SmallVector<QualType, 4> decayedTypes(ArrayRef<Expr const*> arguments, ASTContext const& context)
    {
      return llvm::map_to_vector<4>(arguments,
                                    [&](Expr const* argument)
                                    {
                                      // Only a function that is not overloaded has an address without a target type. No
                                      // other argument fits it.
                                      if (auto const* address = dyn_cast<UnaryOperator>(argument->IgnoreParens());
                                          address != nullptr && address->getOpcode() == UO_AddrOf &&
                                          isa<DependentScopeDeclRefExpr>(address->getSubExpr()->IgnoreParens()))
                                      {
                                        return QualType{context.VoidPtrTy};
                                      }

                                      // In a template, a list of arguments has no type.
                                      return argument->getType().isNull() ? QualType{context.DependentTy}
                                                                          : decayedType(argument->getType(), context);
                                    });
    }

    // Whether the function can also be called with a stop_token in front of its arguments.
    bool canTakeStopToken(FunctionDecl const& function, std::size_t argumentCount, QualType stopToken)
    {
      auto const parameters = function.parameters();

      if (function.getMinRequiredArguments() > argumentCount + 1)
      {
        return false;
      }

      return function.isVariadic() ||
             (!parameters.empty() && (parameters.back()->isParameterPack() || parameters.size() > argumentCount) &&
              (parameters.front()->isParameterPack() || canPassArgument(stopToken, parameters.front()->getType())));
    }

    // The same for a callable in a template, whose type Clang does not know yet.
    bool canTakeStopTokenInTemplate(QualType callable, std::size_t argumentCount, QualType stopToken)
    {
      auto const* record = callable->getAsCXXRecordDecl();

      if (record == nullptr)
      {
        // A pointer refers to a single function, which cannot take another argument.
        auto const* function =
          callable->isPointerType() ? callable->getPointeeType()->getAs<FunctionProtoType>() : nullptr;
        return function != nullptr
                 ? function->isVariadic()
                 : callable->isDependentType() && !callable->isPointerType() && !callable->isMemberPointerType();
      }

      if (!record->hasDefinition() || record->getNumBases() != 0)
      {
        return true;
      }

      return llvm::any_of(record->lookup(record->getASTContext().DeclarationNames.getCXXOperatorName(OO_Call)),
                          [&](NamedDecl const* found)
                          {
                            auto const* function = found->getUnderlyingDecl()->getAsFunction();
                            return function != nullptr && canTakeStopToken(*function, argumentCount, stopToken);
                          });
    }

    // std::jthread passes a stop_token to any callable that accepts it.
    bool canTakeStopToken(QualType callable, ArrayRef<QualType> arguments, ASTContext const& context)
    {
      auto const stopToken = stopTokenType(context);
      auto types = SmallVector<QualType, 4>{callable, stopToken};
      llvm::append_range(types, arguments);

      if (llvm::any_of(types, [](QualType type) { return type->isDependentType(); }))
      {
        return canTakeStopTokenInTemplate(callable, arguments.size(), stopToken);
      }

      return evaluateStandardTrait("is_invocable", types, context).value_or(true) && !canIgnoreArguments(callable);
    }

    // Whether any of the arguments could be the callable of a thread that a function creates in place.
    bool canAnyTakeStopToken(ArrayRef<QualType> arguments, ASTContext const& context)
    {
      return llvm::any_of(llvm::enumerate(arguments),
                          [&](auto const& item)
                          {
                            auto const& [index, argument] = item;
                            auto const [declaration, elements] = getSpecialization(argument);

                            // The arguments of a constructor can come in a tuple.
                            if (declaration != nullptr && hasQualifiedName(*declaration, "std::tuple") &&
                                canAnyTakeStopToken(decayedTypes(typeArguments(elements), context), context))
                            {
                              return true;
                            }

                            return canTakeStopToken(argument, arguments.drop_front(index + 1), context);
                          });
    }

    // Connects the local variables that exchange threads, because they need the same type. A function, a field or
    // another declaration outside the function fixes this type, which the null pointer represents.
    class ExchangeVisitor final : public RecursiveASTVisitor<ExchangeVisitor>
    {
    public:
      explicit ExchangeVisitor(ASTContext const& context)
        : _context{context}
      {
      }

      bool isFixed(VarDecl const& variable) const { return _connections.isEquivalent(nullptr, &variable); }

      bool VisitVarDecl(VarDecl* variable)
      {
        if (variable->hasInit() && containsThreadArgument(variable->getType(), _context))
        {
          connect(variable, variable->getInit());
        }

        return true;
      }

      bool VisitLambdaExpr(LambdaExpr* lambda)
      {
        for (auto const& capture : lambda->captures())
        {
          if (auto* variable = capture.capturesVariable() ? dyn_cast<VarDecl>(capture.getCapturedVar()) : nullptr;
              variable != nullptr && variable->isInitCapture())
          {
            VisitVarDecl(variable);
          }
        }

        return true;
      }

      bool VisitCXXForRangeStmt(CXXForRangeStmt* loop)
      {
        connect(loop->getLoopVariable(), loop->getRangeInit());
        return true;
      }

      bool VisitBinaryOperator(BinaryOperator* binary)
      {
        if (binary->getOpcode() == BO_Assign)
        {
          connect(binary->getLHS(), binary->getRHS());
        }

        return true;
      }

      bool VisitCallExpr(CallExpr* call)
      {
        auto const arguments = ArrayRef<Expr const*>{call->getArgs(), call->getNumArgs()};

        if (auto const* operation = dyn_cast<CXXOperatorCallExpr>(call);
            operation != nullptr && isElementOperator(operation->getOperator()))
        {
          if (operation->getOperator() == OO_Equal && arguments.size() == 2)
          {
            connect(arguments[0], arguments[1]);
          }

          return true;
        }

        auto const* callee = call->getDirectCallee();

        if (callee != nullptr && !isFromStd(*callee))
        {
          fix(arguments);
          return true;
        }

        auto const* object = objectOfCall(*call);

        if (object != nullptr && containsThreadArgument(object->getType(), _context) &&
            canAnyTakeStopToken(decayedTypes(arguments, _context), _context))
        {
          fix(object);
        }

        // A template can call anything.
        if (callee == nullptr)
        {
          fix(arguments);
          return true;
        }

        if (object != nullptr)
        {
          llvm::for_each(arguments, [&](Expr const* argument) { connect(object, argument); });
        }
        // What uses the element decides, as for the members of a pair.
        else if (isElementAccess(*callee))
        {
          return true;
        }
        else if (auto const name = callee->getDeclName();
                 !name.isIdentifier() ||
                 !llvm::is_contained({"move", "forward", "swap", "exchange"}, callee->getName()))
        {
          fix(arguments);
        }
        else if (arguments.size() == 2)
        {
          connect(arguments[0], arguments[1]);
        }

        return true;
      }

      bool VisitCXXConstructExpr(CXXConstructExpr* construction)
      {
        // What the copy initializes is connected instead.
        if (!construction->getConstructor()->isCopyOrMoveConstructor())
        {
          fix(ArrayRef<Expr const*>{construction->getArgs(), construction->getNumArgs()});
        }

        return true;
      }

      bool VisitInitListExpr(InitListExpr* list)
      {
        fix(ArrayRef<Expr const*>{list->inits()});
        return true;
      }

      bool VisitCXXNewExpr(CXXNewExpr* expr)
      {
        fix(expr->getInitializer());
        return true;
      }

      bool TraverseConstructorInitializer(CXXCtorInitializer* initializer)
      {
        fix(initializer->getInit());
        return RecursiveASTVisitor::TraverseConstructorInitializer(initializer);
      }

      bool VisitReturnStmt(ReturnStmt* statement)
      {
        fix(statement->getRetValue());
        return true;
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

      // Null for the call of a member function on the implicit object of a template.
      static Expr const* objectOfCall(CallExpr const& call)
      {
        if (auto const* member = dyn_cast<CXXMemberCallExpr>(&call); member != nullptr)
        {
          return member->getImplicitObjectArgument();
        }

        auto const* callee = call.getCallee()->IgnoreParens();

        if (auto const* member = dyn_cast<UnresolvedMemberExpr>(callee); member != nullptr)
        {
          return member->isImplicitAccess() ? nullptr : member->getBase();
        }

        auto const* member = dyn_cast<CXXDependentScopeMemberExpr>(callee);
        return member == nullptr || member->isImplicitAccess() ? nullptr : member->getBase();
      }

      // std::get or std::get_if with an index. With a type, the call has to change, too.
      static bool isElementAccess(FunctionDecl const& function)
      {
        auto const* arguments = function.getTemplateSpecializationArgs();
        return hasAnyQualifiedName(function, {"std::get", "std::get_if"}) && arguments != nullptr &&
               arguments->size() != 0 && arguments->get(0).getKind() == TemplateArgument::Integral;
      }

      void connect(VarDecl const* target, Expr const* value)
      {
        if (value != nullptr && isThreadWithStopToken(*value, target != nullptr ? target->getType() : QualType{}))
        {
          _connections.unionSets(target, nullptr);
        }

        visitSources(value, [&](VarDecl const* source) { _connections.unionSets(target, source); });
      }

      void connect(Expr const* target, Expr const* value)
      {
        visitSources(target, [&](VarDecl const* source) { connect(source, value); });
      }

      void fix(Expr const* value)
      {
        visitSources(value, [this](VarDecl const* source) { _connections.unionSets(source, nullptr); });
      }

      void fix(ArrayRef<Expr const*> values)
      {
        llvm::for_each(values, [this](Expr const* value) { fix(value); });
      }

      // Whether the value has a thread that can pass a stop_token. Only the type of the object, if it is known, tells
      // what a list of arguments in a template creates.
      bool isThreadWithStopToken(Expr const& value, QualType type = {}) const
      {
        auto arguments = ArrayRef<Expr const*>{};

        if (auto const* construction = dyn_cast<CXXConstructExpr>(&value); construction != nullptr)
        {
          arguments = {construction->getArgs(), construction->getNumArgs()};
          type = construction->getConstructor()->isCopyOrMoveConstructor() ? QualType{} : construction->getType();
        }
        else if (auto const* unresolved = dyn_cast<CXXUnresolvedConstructExpr>(&value); unresolved != nullptr)
        {
          arguments = {unresolved->arguments().begin(), unresolved->getNumArgs()};
          type = unresolved->getTypeAsWritten();
        }
        else if (auto const* list = dyn_cast<InitListExpr>(&value); list != nullptr)
        {
          arguments = ArrayRef<Expr const*>{list->inits()};
        }
        else if (auto const* parens = dyn_cast<ParenListExpr>(&value); parens != nullptr)
        {
          arguments = parens->exprs();
        }

        auto const types = decayedTypes(arguments, _context);

        // Only the first argument of std::thread is the callable.
        if (auto const* record = type.isNull() ? nullptr : type->getAsCXXRecordDecl();
            !types.empty() && record != nullptr && hasQualifiedName(*record, "std::thread"))
        {
          return canTakeStopToken(types.front(), ArrayRef<QualType>{types}.drop_front(), _context);
        }

        return canAnyTakeStopToken(types, _context) ||
               (!isa<LambdaExpr>(value) && llvm::any_of(value.children(),
                                                        [this](Stmt const* child)
                                                        {
                                                          auto const* expr = dyn_cast_or_null<Expr>(child);
                                                          return expr != nullptr && isThreadWithStopToken(*expr);
                                                        }));
      }

      // The variables that the value is, or is a part of. A lambda or an id of a thread is neither.
      void visitSources(Stmt const* statement, llvm::function_ref<void(VarDecl const*)> visit) const
      {
        auto const* expr = dyn_cast_or_null<Expr>(statement);

        if (expr == nullptr)
        {
          return;
        }

        // In a template, a list of arguments has no type.
        if (auto const type = expr->getType(); !type.isNull() &&
                                               !type->isSpecificBuiltinType(BuiltinType::BoundMember) &&
                                               !containsThreadArgument(type, _context))
        {
          return;
        }

        if (auto const* reference = dyn_cast<DeclRefExpr>(expr); reference != nullptr)
        {
          visit(changeableVariable(*reference->getDecl()));
          return;
        }

        auto const* call = dyn_cast<CallExpr>(expr);
        auto const* callee = call != nullptr ? call->getDirectCallee() : nullptr;
        auto const* member = dyn_cast<MemberExpr>(expr);

        // The members of a pair belong to the container.
        if (auto const* operation = dyn_cast<CXXOperatorCallExpr>(expr);
            (callee != nullptr && !isFromStd(*callee) &&
             (operation == nullptr || !isElementOperator(operation->getOperator()))) ||
            (member != nullptr && isa<FieldDecl>(member->getMemberDecl()) && !isFromStd(*member->getMemberDecl())))
        {
          visit(nullptr);
          return;
        }

        llvm::for_each(expr->children(), [&](Stmt const* child) { visitSources(child, visit); });
      }

      // The caller of a function cannot change what a reference or a pointer refers to.
      VarDecl const* changeableVariable(ValueDecl const& declaration) const
      {
        auto const* binding = dyn_cast<BindingDecl>(&declaration);
        auto const* variable =
          dyn_cast_or_null<VarDecl>(binding != nullptr ? binding->getDecomposedDecl() : &declaration);
        return variable != nullptr && variable->isLocalVarDeclOrParm() &&
                   (!isa<ParmVarDecl>(variable) || containsThread(variable->getType(), _context))
                 ? variable
                 : nullptr;
      }

      ASTContext const& _context;
      llvm::EquivalenceClasses<VarDecl const*> _connections;
    };

    bool hasFixedType(VarDecl const& variable, ASTContext const& context)
    {
      FunctionDecl const* function = nullptr;

      for (auto const* scope = variable.getParentFunctionOrMethod(); scope != nullptr;
           scope = cast<Decl>(scope)->getParentFunctionOrMethod())
      {
        if (auto const* enclosing = dyn_cast<FunctionDecl>(scope); enclosing != nullptr)
        {
          function = enclosing;
        }
      }

      if (function == nullptr)
      {
        return false;
      }

      auto visitor = ExchangeVisitor{context};
      // RecursiveASTVisitor takes mutable nodes; this visitor only inspects them.
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
      visitor.TraverseDecl(const_cast<FunctionDecl*>(function));
      return visitor.isFixed(variable);
    }

    // These types already state how threads or signal handlers share them.
    bool isSharedByDesign(QualType type)
    {
      while (auto const* array = type->getAsArrayTypeUnsafe())
      {
        type = array->getElementType();
      }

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
      auto const isInMain = hasAncestor(functionDecl(isDefinition(), isMain()));
      finder->addMatcher(varDecl(isThreadOwner(), unless(isInMain)).bind("threadDecl"), this);
      finder->addMatcher(fieldDecl(isThreadOwner(), unless(isInMain)).bind("threadDecl"), this);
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

  void ThreadingPolicyCheck::registerPPCallbacks(SourceManager const& /*sm*/,
                                                 Preprocessor* pp,
                                                 Preprocessor* /*moduleExpanderPP*/)
  {
    _conditionalCode.attach(*pp);
  }

  // Whether another configuration of the function can use the variable.
  bool ThreadingPolicyCheck::isMentionedLater(VarDecl const& variable)
  {
    auto const* function = cast<Decl>(variable.getParentFunctionOrMethod());
    return _conditionalCode.canMention(variable.getName(), variable.getEndLoc(), function->getEndLoc());
  }

  void ThreadingPolicyCheck::checkThread(DeclaratorDecl const& declaration, ASTContext const& context)
  {
    if (auto const* parameter = dyn_cast<ParmVarDecl>(&declaration);
        parameter != nullptr && isInFunctionType(*parameter))
    {
      return;
    }

    if (auto const* variable = dyn_cast<VarDecl>(&declaration); variable != nullptr && hasFixedType(*variable, context))
    {
      return;
    }

    diag(declaration.getLocation(),
         "prefer std::jthread over std::thread for %select{%1|an unnamed parameter}0; std::jthread joins "
         "automatically and passes a stop_token to a callable that accepts one")
      << (declaration.getIdentifier() == nullptr) << &declaration;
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

    if (auto const* threadDecl = result.Nodes.getNodeAs<DeclaratorDecl>("threadDecl"); inSource(threadDecl))
    {
      _context = result.Context;
      _threads.push_back(threadDecl);
    }

    if (auto const* lockVar = result.Nodes.getNodeAs<VarDecl>("uniqueLock");
        inSource(lockVar) && !lockVar->isReferenced() && !isMentionedLater(*lockVar))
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

  void ThreadingPolicyCheck::onEndOfTranslationUnit()
  {
    for (auto const* thread : _threads)
    {
      checkThread(*thread, *_context);
    }

    _threads.clear();
  }
} // namespace clang::tidy::aobus
