// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ThreadingPolicyCheck.h"

#include "TypeTraits.h"
#include "analysis/ClassFinder.h"
#include "analysis/Conversions.h"
#include "analysis/Declarations.h"
#include "analysis/LookupIndex.h"
#include "analysis/QualifiedNames.h"
#include "analysis/SourceLocations.h"
#include "analysis/ValueTypes.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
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
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/EquivalenceClasses.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/SmallVectorExtras.h>

#include <algorithm>
#include <cstddef>
#include <optional>

using clang::ast_matchers::MatchFinder;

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

#ifdef _MSC_VER
// AST_MATCHER supplies a Builder parameter even when the matcher binds no nodes.
#pragma warning(push)
#pragma warning(disable : 4100)
#endif
    AST_MATCHER(ValueDecl, isThreadOwner)
    {
      return !Node.getType().isNull() && containsThread(Node.getType(), Finder->getASTContext());
    }
#ifdef _MSC_VER
#pragma warning(pop)
#endif

    QualType stopTokenType(ASTContext const& context)
    {
      auto const* token = lookupInStd(&context.Idents.get("stop_token"), context).find_first<CXXRecordDecl>();
      return token != nullptr ? QualType{context.getCanonicalTagType(token)} : context.DependentTy;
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

    bool isDependentFunctionAddress(Expr const* expression)
    {
      if (auto const* address = dyn_cast<UnaryOperator>(expression); address != nullptr)
      {
        return address->getOpcode() == UO_AddrOf &&
               isa<DependentScopeDeclRefExpr>(address->getSubExpr()->IgnoreParens());
      }

      // Even a binary operator& in scope can make Clang represent &T::run as a call.
      auto const* call = dyn_cast<CXXOperatorCallExpr>(expression);
      return call != nullptr && call->getOperator() == OO_Amp && call->getNumArgs() == 1 &&
             isa<DependentScopeDeclRefExpr>(call->getArg(0)->IgnoreParens());
    }

    // Whether the function can also be called with a stop_token in front of its arguments.
    bool canTakeStopToken(FunctionDecl const& function, std::size_t argumentCount, QualType stopToken)
    {
      auto const parameters = function.parameters().take_back(function.getNumNonObjectParams());

      if (function.getMinRequiredExplicitArguments() > argumentCount + 1)
      {
        return false;
      }

      return function.isVariadic() ||
             (!parameters.empty() && (parameters.back()->isParameterPack() || parameters.size() > argumentCount) &&
              (parameters.front()->isParameterPack() || canPassArgument(stopToken, parameters.front()->getType())));
    }

    // A conversion to a function pointer or reference can add another callable signature.
    bool hasCallableConversion(CXXRecordDecl const& record)
    {
      return !record.isLambda() &&
             llvm::any_of(record.getVisibleConversionFunctions(),
                          [](NamedDecl const* found)
                          {
                            auto const* conversion =
                              dyn_cast_or_null<CXXConversionDecl>(found->getUnderlyingDecl()->getAsFunction());

                            if (conversion == nullptr || conversion->isExplicit() || conversion->isDeleted())
                            {
                              return false;
                            }

                            auto const type = conversion->getConversionType().getNonReferenceType();
                            return type->isDependentType() || type->isFunctionType() || type->isFunctionPointerType();
                          });
    }

    // The same for a callable in a template, whose type Clang does not know yet.
    bool canTakeStopTokenInTemplate(QualType callable, std::size_t argumentCount, QualType stopToken)
    {
      auto const* record = callable->getAsCXXRecordDecl();

      if (record == nullptr)
      {
        // Only a variadic function pointer can accept an extra argument.
        auto const* function =
          callable->isPointerType() ? callable->getPointeeType()->getAs<FunctionProtoType>() : nullptr;
        return function != nullptr
                 ? function->isVariadic()
                 : callable->isDependentType() && !callable->isPointerType() && !callable->isMemberPointerType();
      }

      if (!record->hasDefinition() || record->getNumBases() != 0 || hasCallableConversion(*record))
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
      ExchangeVisitor(ASTContext const& context, llvm::DenseMap<SourceLocation, bool> const& fixedAddresses)
        : _context{context}, _fixedAddresses{fixedAddresses}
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

        auto const* callee = call->getDirectCallee();

        if (callee != nullptr && !isLibraryFunction(*callee))
        {
          fix(arguments);
          return true;
        }

        if (auto const* operation = dyn_cast<CXXOperatorCallExpr>(call);
            callee != nullptr && operation != nullptr && isElementOperator(operation->getOperator()))
        {
          if (operation->getOperator() == OO_Equal && arguments.size() == 2)
          {
            connect(arguments[0], arguments[1]);
          }

          return true;
        }

        // Clang has selected thread::swap, but not the conversion of its dependent argument to thread&.
        if (auto const* member = dyn_cast<MemberExpr>(call->getCallee()->IgnoreParens());
            call->isTypeDependent() && member != nullptr &&
            hasQualifiedName(*member->getMemberDecl(), "std::thread::swap") && arguments.size() == 1)
        {
          connectDependentSwap(member->getBase(), arguments.front());
          return true;
        }

        auto const* object = objectOfCall(*call);

        if (object != nullptr && containsThreadArgument(object->getType(), _context) &&
            canAnyTakeStopToken(argumentTypes(arguments), _context))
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

      static bool isLibraryFunction(FunctionDecl const& function)
      {
        if (!function.getASTContext().getSourceManager().isInSystemHeader(function.getLocation()))
        {
          return false;
        }

        if (isFromStd(function))
        {
          return true;
        }

        // libstdc++ declares its normal and debug iterator operators outside std.
        auto const* space = dyn_cast<NamespaceDecl>(function.getDeclContext()->getEnclosingNamespaceContext());
        return isElementOperator(function.getOverloadedOperator()) && space != nullptr &&
               hasAnyQualifiedName(*space, {"__gnu_cxx", "__gnu_debug"});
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

      // A dependent index need not obscure the element type of a known array or container.
      bool hasThreadSubscript(QualType type) const
      {
        auto const isThread = [](Type const* element)
        {
          auto const* record = element->getAsCXXRecordDecl();
          return record != nullptr && hasQualifiedName(*record, "std::thread");
        };

        if (type->isPointerType() || type->isArrayType())
        {
          return isThread(type->getPointeeOrArrayElementType());
        }

        auto const* record = type->getAsCXXRecordDecl();

        if (record == nullptr || type->isDependentType() || !containsThread(type, _context))
        {
          return false;
        }

        auto const returnsThread = [&](NamedDecl const* declaration)
        {
          auto const* method = dyn_cast<CXXMethodDecl>(declaration->getUnderlyingDecl());
          return method != nullptr && isLibraryFunction(*method) && method->getReturnType()->isLValueReferenceType() &&
                 isThread(method->getReturnType()->getPointeeType().getTypePtr());
        };
        auto const methods = record->lookup(_context.DeclarationNames.getCXXOperatorName(OO_Subscript));
        return !methods.empty() && llvm::all_of(methods, returnsThread);
      }

      void connectDependentSwap(Expr const* object, Expr const* argument)
      {
        if (auto const* index = dyn_cast<ArraySubscriptExpr>(argument->IgnoreParens()); index != nullptr)
        {
          auto const* base = index->getLHS();

          if (hasThreadSubscript(base->getType()) &&
              tryVisitSources(base, [&](VarDecl const* source) { connect(source, object); }))
          {
            return;
          }

          fix(base);
        }

        fix(object);
      }

      void connect(VarDecl const* target, Expr const* value)
      {
        if (value != nullptr && isThreadWithStopToken(*value, target != nullptr ? target->getType() : QualType{}))
        {
          _connections.unionSets(target, nullptr);
        }

        tryVisitSources(value, [&](VarDecl const* source) { _connections.unionSets(target, source); });
      }

      void connect(Expr const* target, Expr const* value)
      {
        tryVisitSources(target, [&](VarDecl const* source) { connect(source, value); });
      }

      void fix(Expr const* value)
      {
        tryVisitSources(value, [this](VarDecl const* source) { _connections.unionSets(source, nullptr); });
      }

      void fix(ArrayRef<Expr const*> values)
      {
        llvm::for_each(values, [this](Expr const* value) { fix(value); });
      }

      // The types that a thread stores for the arguments.
      SmallVector<QualType, 4> argumentTypes(ArrayRef<Expr const*> arguments) const
      {
        auto const storedType = [this](Expr const* argument)
        {
          // A fixed-arity function cannot take another argument. Its type still matters as a callback argument.
          if (auto const* written = argument->IgnoreParens();
              isDependentFunctionAddress(written) && _fixedAddresses.lookup(written->getExprLoc()))
          {
            return QualType{_context.getPointerType(_context.DependentTy)};
          }

          // In a template, a list of arguments has no type.
          auto const type = argument->getType();
          return type.isNull() ? QualType{_context.DependentTy} : decayedType(type, _context);
        };
        return llvm::map_to_vector<4>(arguments, storedType);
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

        auto const types = argumentTypes(arguments);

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

      // A factory fixes the result type even through a function pointer or a wrapper such as std::function.
      static bool isFactory(CallExpr const& call)
      {
        auto const* callee = call.getDirectCallee();
        return callee == nullptr || !isLibraryFunction(*callee) || callee->getOverloadedOperator() == OO_Call ||
               hasAnyQualifiedName(*callee, {"std::invoke", "std::invoke_r", "std::apply"});
      }

      // The variables that the value is, or is a part of. A lambda or an id of a thread is neither.
      bool tryVisitSources(Stmt const* statement, llvm::function_ref<void(VarDecl const*)> visit) const
      {
        auto const* expr = dyn_cast_or_null<Expr>(statement);

        if (expr == nullptr)
        {
          return false;
        }

        // In a template, a list of arguments has no type.
        if (auto const type = expr->getType(); !type.isNull() &&
                                               !type->isSpecificBuiltinType(BuiltinType::BoundMember) &&
                                               !containsThreadArgument(type, _context))
        {
          return false;
        }

        if (auto const* reference = dyn_cast<DeclRefExpr>(expr); reference != nullptr)
        {
          visit(changeableVariable(*reference->getDecl()));
          return true;
        }

        auto const* call = dyn_cast<CallExpr>(expr);

        // The members of a pair belong to the container.
        if (auto const* member = dyn_cast<MemberExpr>(expr);
            (call != nullptr && isFactory(*call)) ||
            (member != nullptr && isa<FieldDecl>(member->getMemberDecl()) && !isFromStd(*member->getMemberDecl())))
        {
          visit(nullptr);
          return true;
        }

        bool found = false;

        for (auto const* child : expr->children())
        {
          found = tryVisitSources(child, visit) || found;
        }

        // A standard iterator adaptor can dereference a user iterator with no traceable thread owner.
        auto const* function = call != nullptr ? call->getDirectCallee() : nullptr;

        if (!found && function != nullptr && isElementOperator(function->getOverloadedOperator()))
        {
          visit(nullptr);
          return true;
        }

        return found;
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
      llvm::DenseMap<SourceLocation, bool> const& _fixedAddresses;
      llvm::EquivalenceClasses<VarDecl const*> _connections;
    };

    FunctionDecl const* outermostFunction(VarDecl const& variable)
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

      return function;
    }

    bool isIgnoredVolatileField(DeclaratorDecl const& declaration, ArrayRef<StringRef> ignoredRecords)
    {
      auto const* field = dyn_cast<FieldDecl>(&declaration);

      if (field == nullptr)
      {
        return false;
      }

      auto const* record = dyn_cast_or_null<CXXRecordDecl>(field->getParent());
      return record == nullptr || field->isUnnamedBitField() ||
             (record->isLocalClass() == nullptr && hasAnyQualifiedName(*record, ignoredRecords));
    }

    QualType unwrapSharedType(QualType type)
    {
      if (auto const* array = dyn_cast<ArrayType>(type.getTypePtr()); array != nullptr)
      {
        return array->getElementType();
      }

      // type_identity_t can lose a typedef during substitution. Its argument retains the original spelling.
      if (isa<TemplateSpecializationType>(type.getTypePtr()))
      {
        auto const [declaration, arguments] = getSpecialization(type);

        if (declaration != nullptr && hasQualifiedName(*declaration, "std::type_identity_t") && arguments.size() == 1 &&
            arguments.front().getKind() == TemplateArgument::Type)
        {
          return arguments.front().getAsType();
        }
      }

      return type->getLocallyUnqualifiedSingleStepDesugaredType();
    }

    // These types already state how threads or signal handlers share them.
    bool isSharedByDesign(QualType type, SourceManager const& sources)
    {
      // Canonical types cannot distinguish sig_atomic_t from its underlying integer type.
      while (true)
      {
        if (auto const* alias = dyn_cast<TypedefType>(type.getTypePtr());
            alias != nullptr && hasAnyQualifiedName(*alias->getDecl(), {"sig_atomic_t", "std::sig_atomic_t"}) &&
            sources.isInSystemHeader(alias->getDecl()->getLocation()))
        {
          return true;
        }

        auto const next = unwrapSharedType(type);

        if (next.getTypePtr() == type.getTypePtr())
        {
          break;
        }

        type = next;
      }

      NamedDecl const* declaration = type->getAsCXXRecordDecl();

      // A dependent std::atomic<T> has a known template but no record yet.
      if (declaration == nullptr && type->isDependentType())
      {
        declaration = getSpecialization(type.getCanonicalType()).declaration;
      }

      return declaration != nullptr &&
             hasAnyQualifiedName(*declaration, {"std::atomic", "std::atomic_flag", "std::atomic_ref"});
    }
  } // namespace

  ThreadingPolicyCheck::ThreadingPolicyCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _rules{utils::options::parseStringList(Options.get("Rules", "Jthread;ScopedLock;Volatile"))}
    , _ignoredVolatileRecords{utils::options::parseStringList(Options.get("IgnoredVolatileRecords", ""))}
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
    Options.store(options, "IgnoredVolatileRecords", utils::options::serializeStringList(_ignoredVolatileRecords));
  }

  bool ThreadingPolicyCheck::isScopedLockEnabled() const
  {
    return getLangOpts().CPlusPlus17 && std::ranges::contains(_rules, "ScopedLock");
  }

  void ThreadingPolicyCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    if (getLangOpts().CPlusPlus20 && std::ranges::contains(_rules, "Jthread"))
    {
      auto const isInMain = hasAncestor(functionDecl(isDefinition(), isMain()));
      finder->addMatcher(varDecl(isThreadOwner(), unless(isInMain)).bind("threadDecl"), this);
      finder->addMatcher(fieldDecl(isThreadOwner(), unless(isInMain)).bind("threadDecl"), this);

      // Only an instantiation can show what &T::run denotes, including a hidden friend operator&.
      auto const builtin =
        unaryOperator(hasOperatorName("&"), unless(isTypeDependent()), unless(isExpansionInSystemHeader()));
      auto const overloaded = cxxOperatorCallExpr(hasOverloadedOperatorName("&"),
                                                  argumentCountIs(1),
                                                  callee(functionDecl()),
                                                  unless(isExpansionInSystemHeader()));
      finder->addMatcher(traverse(TK_AsIs, builtin.bind("address")), this);
      finder->addMatcher(traverse(TK_AsIs, overloaded.bind("address")), this);
    }

    if (isScopedLockEnabled())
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

    if (std::ranges::contains(_rules, "Volatile"))
    {
      finder->addMatcher(varDecl(hasType(isVolatileQualified())).bind("volatileDecl"), this);
      finder->addMatcher(fieldDecl(hasType(isVolatileQualified())).bind("volatileDecl"), this);
    }
  }

  void ThreadingPolicyCheck::registerPPCallbacks(SourceManager const& /*sm*/,
                                                 Preprocessor* pp,
                                                 Preprocessor* /*moduleExpanderPP*/)
  {
    if (isScopedLockEnabled())
    {
      _conditionalCode.attach(*pp);
    }
  }

  // Whether another configuration of the function can use the variable.
  bool ThreadingPolicyCheck::isMentionedLater(VarDecl const& variable)
  {
    auto const* function = cast<Decl>(variable.getParentFunctionOrMethod());
    return _conditionalCode.canMention(variable.getName(), variable.getEndLoc(), function->getEndLoc());
  }

  void ThreadingPolicyCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const inSource = [&result](DeclaratorDecl const* decl)
    {
      auto const* parameter = dyn_cast_or_null<ParmVarDecl>(decl);
      return decl != nullptr && isUserFileLocation(decl->getLocation(), *result.SourceManager) &&
             (parameter == nullptr || !isInFunctionType(*parameter)) && !isInstantiatedDeclaration(*decl);
    };

    if (auto const* address = result.Nodes.getNodeAs<Expr>("address"); address != nullptr)
    {
      auto const* builtin = dyn_cast<UnaryOperator>(address);
      auto const* function =
        builtin != nullptr ? builtin->getSubExpr()->getType()->getAs<FunctionProtoType>() : nullptr;

      // Require at least one resolved address. A single contrary instantiation vetoes the suggestion.
      if (function != nullptr && !function->isVariadic())
      {
        _fixedAddresses.try_emplace(address->getExprLoc(), true);
      }
      else
      {
        _fixedAddresses[address->getExprLoc()] = false;
      }

      return;
    }

    if (auto const* threadDecl = result.Nodes.getNodeAs<DeclaratorDecl>("threadDecl"); inSource(threadDecl))
    {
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

    if (auto const* volatileDecl = result.Nodes.getNodeAs<DeclaratorDecl>("volatileDecl");
        inSource(volatileDecl) && !isIgnoredVolatileField(*volatileDecl, _ignoredVolatileRecords) &&
        !isSharedByDesign(volatileDecl->getType(), *result.SourceManager))
    {
      // An unnamed parameter's location can be the closing parenthesis, even when a macro supplies the type.
      bool const unnamed = isa<ParmVarDecl>(volatileDecl) && volatileDecl->getIdentifier() == nullptr;
      auto const location = unnamed ? volatileDecl->getBeginLoc() : volatileDecl->getLocation();

      if (unnamed && !isUserFileLocation(location, *result.SourceManager))
      {
        return;
      }

      diag(location,
           "%select{%1|an unnamed parameter}0 is volatile; for inter-thread synchronization use std::atomic or a lock")
        << unnamed << volatileDecl;
    }
  }

  void ThreadingPolicyCheck::onEndOfTranslationUnit()
  {
    // Matches arrive in traversal order. Variables in nested lambdas share the enclosing function's graph.
    FunctionDecl const* current = nullptr;
    auto optExchanges = std::optional<ExchangeVisitor>{};

    for (auto const* thread : _threads)
    {
      auto const* variable = dyn_cast<VarDecl>(thread);
      auto const* function = variable != nullptr ? outermostFunction(*variable) : nullptr;

      if (function != nullptr)
      {
        if (!optExchanges || function != current)
        {
          current = function;
          optExchanges.emplace(function->getASTContext(), _fixedAddresses);
          // RecursiveASTVisitor takes mutable nodes; this visitor only inspects them.
          // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
          optExchanges->TraverseDecl(const_cast<FunctionDecl*>(function));
        }

        if (optExchanges->isFixed(*variable))
        {
          continue;
        }
      }

      diag(thread->getLocation(),
           "prefer std::jthread over std::thread for %select{%1|an unnamed parameter}0; std::jthread joins "
           "automatically and passes a stop_token to a callable that accepts one")
        << (thread->getIdentifier() == nullptr) << thread;
    }

    _threads.clear();
    _fixedAddresses.clear();
  }
} // namespace clang::tidy::aobus
