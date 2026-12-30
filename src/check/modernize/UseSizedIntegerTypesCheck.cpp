// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseSizedIntegerTypesCheck.h"

#include "analysis/Declarations.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Attr.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclObjC.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/ExprObjC.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/OperatorKinds.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/TargetInfo.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/EquivalenceClasses.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/Support/Casting.h>

#include <cstdint>
#include <string>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  void UseSizedIntegerTypesCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    auto const captureField = allOf(isImplicit(), hasDeclContext(cxxRecordDecl(isLambda())));
    auto const declarations = anyOf(varDecl(), fieldDecl(unless(captureField)), functionDecl());
    finder->addMatcher(declaratorDecl(declarations, unless(isExpansionInSystemHeader())).bind("decl"), this);
    finder->addMatcher(explicitCastExpr(unless(isExpansionInSystemHeader())).bind("cast"), this);
  }

  namespace
  {
    bool isFixedOperatorParameter(FunctionDecl const& function, ParmVarDecl const& parameter)
    {
      auto const op = function.getOverloadedOperator();
      return function.getLiteralIdentifier() != nullptr ||
             ((op == OO_PlusPlus || op == OO_MinusMinus) &&
              parameter.getType()->isSpecificBuiltinType(BuiltinType::Int));
    }

    bool hasFixedInterface(ValueDecl const* decl)
    {
      auto const* function = llvm::dyn_cast<FunctionDecl>(decl);

      if (auto const* parameter = llvm::dyn_cast<ParmVarDecl>(decl); parameter != nullptr)
      {
        auto const* context = parameter->getDeclContext();
        function = llvm::dyn_cast<FunctionDecl>(context);

        if (llvm::isa<ObjCMethodDecl>(context) || isInFunctionType(*parameter) ||
            (function != nullptr && isFixedOperatorParameter(*function, *parameter)))
        {
          return true;
        }
      }

      if (function != nullptr)
      {
        auto const* method = llvm::dyn_cast<CXXMethodDecl>(function);
        // Check the lambda's written return type on its call operator, not again on the implicit invoker.
        if (method != nullptr && method->isLambdaStaticInvoker())
        {
          return true;
        }

        // The overridden function is unknown while a base class depends on a template argument.
        return function->isMain() || function->isExternC() ||
               (method != nullptr && (method->size_overridden_methods() > 0 || method->hasAttr<OverrideAttr>() ||
                                      method->hasAttr<FinalAttr>()));
      }

      auto const* variable = llvm::dyn_cast<VarDecl>(decl);
      return variable != nullptr && variable->isExternC();
    }

    // Whether code that this translation unit does not contain can pass the ivar to a C function.
    bool hasUnknownUses(ObjCIvarDecl const& ivar)
    {
      // Subclasses can use exposed ivars; other translation units' categories
      // can use even private ivars declared in a header.
      auto const& sm = ivar.getASTContext().getSourceManager();
      auto const* classInterface = ivar.getContainingInterface();
      return ivar.getCanonicalAccessControl() != ObjCIvarDecl::Private ||
             !sm.isWrittenInMainFile(sm.getSpellingLoc(ivar.getLocation())) || classInterface == nullptr ||
             classInterface->getImplementation() == nullptr;
    }

    // Finds the integer in declarations such as `int const&` and `int* values[2]`.
    BuiltinTypeLoc integerLoc(TypeLoc loc)
    {
      while (true)
      {
        loc = loc.getUnqualifiedLoc();

        if (auto const pointer = loc.getAs<PointerTypeLoc>(); !pointer.isNull())
        {
          loc = pointer.getPointeeLoc();
        }
        else if (auto const reference = loc.getAs<ReferenceTypeLoc>(); !reference.isNull())
        {
          loc = reference.getPointeeLoc();
        }
        else if (auto const member = loc.getAs<MemberPointerTypeLoc>(); !member.isNull())
        {
          loc = member.getPointeeLoc();
        }
        else if (auto const array = loc.getAs<ArrayTypeLoc>(); !array.isNull())
        {
          loc = array.getElementLoc();
        }
        else if (auto const paren = loc.getAs<ParenTypeLoc>(); !paren.isNull())
        {
          loc = paren.getInnerLoc();
        }
        else
        {
          return loc.getAs<BuiltinTypeLoc>();
        }
      }
    }

    TypeLoc writtenType(DeclaratorDecl const* decl, ExplicitCastExpr const* cast)
    {
      if (auto const* function = llvm::dyn_cast_or_null<FunctionDecl>(decl); function != nullptr)
      {
        auto const functionLoc = function->getFunctionTypeLoc();
        return functionLoc.isNull() ? TypeLoc{} : functionLoc.getReturnLoc();
      }

      auto const* info = decl != nullptr ? decl->getTypeSourceInfo() : cast->getTypeInfoAsWritten();
      return info != nullptr ? info->getTypeLoc() : TypeLoc{};
    }

    // The declarators in `long left, right;` share one type specifier.
    SourceLocation integerLocation(DeclaratorDecl const& decl)
    {
      auto const typeLoc = writtenType(&decl, nullptr);
      auto const builtin = typeLoc.isNull() ? BuiltinTypeLoc{} : integerLoc(typeLoc);
      return builtin.isNull() ? SourceLocation{} : builtin.getBeginLoc();
    }

    // A parameter belongs to one declaration of a function, and a variable can have several.
    ValueDecl const* representative(ValueDecl const* decl)
    {
      auto const* variable = llvm::dyn_cast_or_null<VarDecl>(decl);
      auto const* parameter = llvm::dyn_cast_or_null<ParmVarDecl>(variable);
      auto const* function = parameter != nullptr ? llvm::dyn_cast<FunctionDecl>(parameter->getDeclContext())
                                                  : llvm::dyn_cast_or_null<FunctionDecl>(decl);

      // C parameters and globals belong to the fixed class even if their declarations are in a skipped system header.
      if (variable != nullptr && (function != nullptr ? function->isExternC() : variable->isExternC()))
      {
        return nullptr;
      }

      if (parameter == nullptr)
      {
        auto const* pattern = function != nullptr ? function->getTemplateInstantiationPattern() : nullptr;
        decl = pattern != nullptr ? pattern : decl;
        return decl != nullptr ? llvm::cast<ValueDecl>(decl->getCanonicalDecl()) : nullptr;
      }

      if (function == nullptr || parameter->getFunctionScopeDepth() != 0)
      {
        return decl;
      }

      auto const* pattern = function->getTemplateInstantiationPattern();
      auto const* definition = pattern != nullptr ? pattern : function->getDefinition();
      function = definition != nullptr ? definition : function->getCanonicalDecl();
      auto const index = parameter->getFunctionScopeIndex();
      return index < function->getNumParams() ? function->getParamDecl(index) : decl;
    }

    // Connects the declarations that a pointer, a reference or a type specifier ties together.
    //
    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    class ConnectionVisitor : public RecursiveASTVisitor<ConnectionVisitor>
    {
    public:
      explicit ConnectionVisitor(llvm::EquivalenceClasses<ValueDecl const*>& connections)
        : _connections{connections}
      {
      }

      bool VisitCallExpr(CallExpr* call)
      {
        if (isExternCCall(*call))
        {
          llvm::for_each(call->arguments(), [this](Expr const* argument) { visitExternCArgument(*argument); });
        }

        // In install(make()), the C parameter fixes make's result, not make's own parameters.
        if (auto const* callee = call->getDirectCallee(); callee != nullptr)
        {
          bool const hasObject = llvm::isa<CXXOperatorCallExpr>(call) && llvm::isa<CXXMethodDecl>(callee);
          connectArguments(*callee, ArrayRef{call->getArgs(), call->getNumArgs()}.drop_front(hasObject ? 1 : 0));
        }

        return true;
      }

      bool VisitCXXConstructExpr(CXXConstructExpr* construct)
      {
        connectArguments(*construct->getConstructor(), ArrayRef{construct->getArgs(), construct->getNumArgs()});
        return true;
      }

      bool VisitDeclaratorDecl(DeclaratorDecl* decl)
      {
        // `long left, *right;` has one type specifier.
        if (auto const location = integerLocation(*decl); location.isValid())
        {
          auto const [specifier, isNew] = _specifiers.try_emplace(location, decl);

          if (!isNew)
          {
            connect(specifier->second, decl);
          }
        }

        return true;
      }

      bool VisitFunctionDecl(FunctionDecl* function)
      {
        if (function->doesThisDeclarationHaveABody())
        {
          connectResults(*function, *function->getBody());
        }

        return true;
      }

      bool VisitVarDecl(VarDecl* variable)
      {
        connectValue(variable, variable->getType(), variable->getInit());
        return true;
      }

      bool VisitFieldDecl(FieldDecl* field)
      {
        connectValue(field, field->getType(), field->getInClassInitializer());
        return true;
      }

      bool VisitCXXConstructorDecl(CXXConstructorDecl* constructor)
      {
        for (auto const* initializer : constructor->inits())
        {
          if (auto const* field = initializer->getAnyMember(); field != nullptr)
          {
            connectValue(field, field->getType(), initializer->getInit());
          }
        }

        return true;
      }

      bool VisitBinaryOperator(BinaryOperator* binary)
      {
        if (auto const* target = binary->getLHS(); binary->getOpcode() == BO_Assign)
        {
          connectValue(referencedDecl(target), target->getType(), binary->getRHS());
        }

        return true;
      }

      void connectCallbacks()
      {
        if (_callbacks.empty())
        {
          return;
        }

        auto pending = llvm::SmallVector<FunctionDecl const*>{};
        auto const enqueue = [&](ValueDecl const* decl)
        {
          _connections.insert(decl);

          for (auto const* member : _connections.members(decl))
          {
            if (auto const found = _callbacks.find(member); found != _callbacks.end())
            {
              pending.append(found->second);
            }
          }
        };

        // A callback can return or take another callback. Visit each newly fixed class before merging it.
        auto const fix = [&](ValueDecl const* decl)
        {
          decl = representative(decl);

          if (!isDependent(decl) && !_connections.isEquivalent(nullptr, decl))
          {
            enqueue(decl);
            _connections.unionSets(nullptr, decl);
          }
        };

        enqueue(nullptr);

        while (!pending.empty())
        {
          auto const* function = pending.pop_back_val();
          fix(function);
          llvm::for_each(function->parameters(), fix);
        }
      }

    private:
      void connect(ValueDecl const* left, ValueDecl const* right)
      {
        left = representative(left);
        right = representative(right);

        // The type of a template's parameter or result can differ in each specialization.
        if (!isDependent(left) && !isDependent(right))
        {
          _connections.unionSets(left, right);
        }
      }

      static bool isDependent(ValueDecl const* decl)
      {
        auto const* function = llvm::dyn_cast_or_null<FunctionDecl>(decl);
        return decl != nullptr &&
               (function != nullptr ? function->getReturnType() : decl->getType())->isDependentType();
      }

      // A value converts, but a pointer or a reference needs the same type.
      void connectValue(ValueDecl const* target, QualType type, Expr const* value)
      {
        if (target == nullptr || value == nullptr || !(type->isPointerType() || type->isReferenceType()))
        {
          return;
        }

        value = value->IgnoreParenImpCasts();

        if (auto const* list = llvm::dyn_cast<InitListExpr>(value); list != nullptr && list->getNumInits() == 1)
        {
          value = list->getInit(0)->IgnoreParenImpCasts();
        }

        if (auto const* unary = llvm::dyn_cast<UnaryOperator>(value);
            unary != nullptr && unary->getOpcode() == UO_Deref)
        {
          value = unary->getSubExpr()->IgnoreParenImpCasts();
        }

        if (auto const* choice = llvm::dyn_cast<ConditionalOperator>(value); choice != nullptr)
        {
          connectValue(target, type, choice->getTrueExpr());
          connectValue(target, type, choice->getFalseExpr());
          return;
        }

        if (type->isFunctionPointerType())
        {
          if (auto const* lambda = lambdaCallback(*value); lambda != nullptr)
          {
            _callbacks[representative(target)].push_back(lambda);
            return;
          }
        }

        if (auto const* call = llvm::dyn_cast<CallExpr>(value); call != nullptr)
        {
          if (isExternCCall(*call))
          {
            connect(target, nullptr);
          }
          else if (auto const* callee = representative(call->getDirectCallee()); callee != nullptr)
          {
            connect(target, callee);

            // A template can return one of its arguments.
            if (isDependent(callee))
            {
              llvm::for_each(call->arguments(), [&](Expr const* argument) { connectValue(target, type, argument); });
            }
          }
        }
        else if (auto const* source = llvm::isa<ExplicitCastExpr>(value) ? nullptr : referencedDecl(value);
                 source != nullptr)
        {
          // A fixed return type alone does not make a function a callback. Wait until
          // we know whether the pointer itself reaches a C interface.
          if (auto const* function = llvm::dyn_cast<FunctionDecl>(source); function != nullptr)
          {
            _callbacks[representative(target)].push_back(function);
          }
          else
          {
            connect(target, source);
          }
        }
      }

      void connectArguments(FunctionDecl const& callee, ArrayRef<Expr const*> arguments)
      {
        for (auto const& [parameter, argument] : llvm::zip(callee.parameters(), arguments))
        {
          connectValue(parameter, parameter->getType(), argument);
        }
      }

      void connectResults(FunctionDecl const& function, Stmt const& statement)
      {
        if (auto const* result = llvm::dyn_cast<ReturnStmt>(&statement); result != nullptr)
        {
          connectValue(&function, function.getReturnType(), result->getRetValue());
        }

        for (auto const* child : statement.children())
        {
          if (child != nullptr && !llvm::isa<LambdaExpr, BlockExpr>(child))
          {
            connectResults(function, *child);
          }
        }
      }

      static CXXMethodDecl const* lambdaCallback(Expr const& argument)
      {
        auto const* value = argument.IgnoreUnlessSpelledInSource();

        // +[](int value) {} is a function pointer.
        if (auto const* unary = llvm::dyn_cast<UnaryOperator>(value); unary != nullptr && unary->getOpcode() == UO_Plus)
        {
          value = unary->getSubExpr()->IgnoreUnlessSpelledInSource();
        }

        // A dependent initializer such as Result (*callback)(Arg)(input) can still be an untyped ParenListExpr.
        auto const type = value->getType();
        auto const* closure = type.isNull() ? nullptr : type->getAsCXXRecordDecl();
        return closure != nullptr && closure->isLambda() ? closure->getLambdaCallOperator() : nullptr;
      }

      void visitExternCArgument(Expr const& argument)
      {
        if (auto const* choice = llvm::dyn_cast<ConditionalOperator>(argument.IgnoreParenImpCasts());
            choice != nullptr && (argument.getType()->isPointerType() || argument.isGLValue()))
        {
          for (auto const* branch : {choice->getTrueExpr(), choice->getFalseExpr()})
          {
            if (!llvm::isa<ExplicitCastExpr>(branch->IgnoreParenImpCasts()))
            {
              visitExternCArgument(*branch);
            }
          }

          return;
        }

        auto const* lambda = lambdaCallback(argument);
        auto const* decl = lambda != nullptr ? lambda : referencedDecl(&argument);

        if (auto const* function = llvm::dyn_cast_or_null<FunctionDecl>(decl); function != nullptr)
        {
          _callbacks[nullptr].push_back(function);
        }
        else if (decl != nullptr)
        {
          connect(decl, nullptr);
        }
      }

      static bool isExternCCall(CallExpr const& call)
      {
        if (auto const* callee = call.getDirectCallee(); callee != nullptr)
        {
          return callee->isExternC();
        }

        // An argument that depends on a template parameter leaves the call unresolved.
        auto const* overloads = llvm::dyn_cast<OverloadExpr>(call.getCallee()->IgnoreParenImpCasts());
        return overloads != nullptr && llvm::any_of(overloads->decls(),
                                                    [](NamedDecl const* declaration)
                                                    {
                                                      auto const* function =
                                                        declaration->getUnderlyingDecl()->getAsFunction();
                                                      return function != nullptr && function->isExternC();
                                                    });
      }

      static ValueDecl const* referencedDecl(Expr const* expr)
      {
        if (expr == nullptr)
        {
          return nullptr;
        }

        expr = expr->IgnoreParenCasts();

        if (auto const* declRef = llvm::dyn_cast<DeclRefExpr>(expr); declRef != nullptr)
        {
          return declRef->getDecl();
        }

        if (auto const* memberExpr = llvm::dyn_cast<MemberExpr>(expr); memberExpr != nullptr)
        {
          return memberExpr->getMemberDecl();
        }

        if (auto const* ivarRef = llvm::dyn_cast<ObjCIvarRefExpr>(expr); ivarRef != nullptr)
        {
          return ivarRef->getDecl();
        }

        if (auto const* unOp = llvm::dyn_cast<UnaryOperator>(expr); unOp != nullptr)
        {
          return referencedDecl(unOp->getSubExpr());
        }

        if (auto const* subscript = llvm::dyn_cast<ArraySubscriptExpr>(expr); subscript != nullptr)
        {
          return referencedDecl(subscript->getBase());
        }

        if (auto const* binary = llvm::dyn_cast<BinaryOperator>(expr);
            binary != nullptr && binary->isAdditiveOp() && binary->getType()->isPointerType())
        {
          auto const* left = binary->getLHS();
          return referencedDecl(left->IgnoreParenImpCasts()->getType()->isIntegerType() ? binary->getRHS() : left);
        }

        return nullptr;
      }

      llvm::EquivalenceClasses<ValueDecl const*>& _connections;
      llvm::DenseMap<SourceLocation, ValueDecl const*> _specifiers;
      llvm::DenseMap<ValueDecl const*, llvm::SmallVector<FunctionDecl const*, 1>> _callbacks;
    };

    struct FixedWidthType final
    {
      std::string name;
      bool isSameType = false;
    };

    // std::int64_t is long on some targets and long long on others.
    FixedWidthType fixedWidthType(BuiltinType const& type, ASTContext const& context)
    {
      auto const& target = context.getTargetInfo();
      bool const isSigned = type.isSignedInteger();
      auto const width = static_cast<std::uint32_t>(context.getTypeSize(&type));
      auto fixedType = target.getIntTypeByWidth(width, true);

      if (width == target.getShortWidth())
      {
        fixedType = target.getInt16Type();
      }
      else if (width == target.getLongLongWidth())
      {
        fixedType = target.getInt64Type();
      }

      auto kind = BuiltinType::Void;

      switch (fixedType)
      {
        case TargetInfo::SignedShort: kind = isSigned ? BuiltinType::Short : BuiltinType::UShort; break;
        case TargetInfo::SignedInt: kind = isSigned ? BuiltinType::Int : BuiltinType::UInt; break;
        case TargetInfo::SignedLong: kind = isSigned ? BuiltinType::Long : BuiltinType::ULong; break;
        case TargetInfo::SignedLongLong: kind = isSigned ? BuiltinType::LongLong : BuiltinType::ULongLong; break;
        default: break;
      }

      return {
        .name = (isSigned ? "std::int" : "std::uint") + std::to_string(width) + "_t",
        .isSameType = kind == type.getKind(),
      };
    }
  } // namespace

  bool UseSizedIntegerTypesCheck::isConnectedToExternC(ValueDecl const& decl)
  {
    if (auto const* ivar = llvm::dyn_cast<ObjCIvarDecl>(&decl); ivar != nullptr && hasUnknownUses(*ivar))
    {
      return true;
    }

    if (!_hasConnections)
    {
      auto const& context = decl.getASTContext();
      auto visitor = ConnectionVisitor{_connections};

      for (auto* declaration : context.getTranslationUnitDecl()->decls())
      {
        if (!context.getSourceManager().isInSystemHeader(declaration->getLocation()))
        {
          visitor.TraverseDecl(declaration);
        }
      }

      visitor.connectCallbacks();
      _hasConnections = true;
    }

    return _connections.isEquivalent(nullptr, representative(&decl));
  }

  void UseSizedIntegerTypesCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* decl = result.Nodes.getNodeAs<DeclaratorDecl>("decl");
    auto const typeLoc = writtenType(decl, result.Nodes.getNodeAs<ExplicitCastExpr>("cast"));
    auto const builtinLoc = typeLoc.isNull() ? BuiltinTypeLoc{} : integerLoc(typeLoc);

    if (builtinLoc.isNull())
    {
      return;
    }

    auto const loc = builtinLoc.getBeginLoc();
    auto const* type = builtinLoc.getTypePtr();

    if (loc.isInvalid() || loc.isMacroID())
    {
      return;
    }

    auto replacement = FixedWidthType{};

    switch (type->getKind())
    {
      case BuiltinType::Short:
      case BuiltinType::UShort:
      case BuiltinType::Int:
      case BuiltinType::UInt:
      case BuiltinType::LongLong:
      case BuiltinType::ULongLong: replacement = fixedWidthType(*type, *result.Context); break;
      case BuiltinType::Long:
      case BuiltinType::ULong: break;
      default: return;
    }

    // The template itself shows how it uses its variables.
    if (decl != nullptr && (hasFixedInterface(decl) || isConnectedToExternC(*decl) || isInstantiatedDeclaration(*decl)))
    {
      return;
    }

    auto const name = type->getName(result.Context->getPrintingPolicy());

    if (replacement.name.empty())
    {
      diag(loc, "prefer explicit sized integer types over '%0' (review external C API compatibility)") << name;
      return;
    }

    diag(loc, "prefer explicit sized integer type '%0' over '%1'%select{; they are different types on this target|}2")
      << replacement.name << name << replacement.isSameType;
  }
} // namespace clang::tidy::aobus
