// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "InitializerSyntax.h"

#include "InitializationComparison.h"
#include "analysis/ValueTypes.h"

#include <clang/AST/ASTConcept.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/DeclarationName.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/NestedNameSpecifierBase.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/Basic/LLVM.h>
#include <clang/Lex/Lexer.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/Sequence.h>
#include <llvm/ADT/SmallPtrSet.h>

#include <algorithm>

namespace clang::tidy::aobus
{
  namespace
  {
    bool isInitializerList(QualType type)
    {
      auto const* record = sourceKnownRecord(type.getNonReferenceType());
      return record != nullptr && record->isInStdNamespace() && record->getName() == "initializer_list";
    }
  } // namespace

  CXXRecordDecl const* sourceKnownRecord(QualType type)
  {
    type = type.getCanonicalType();

    if (auto const* record = type->getAsCXXRecordDecl(); record != nullptr)
    {
      return record;
    }

    if (auto const* specialization = type->getAs<TemplateSpecializationType>(); specialization != nullptr)
    {
      if (auto const* classTemplate =
            dyn_cast_or_null<ClassTemplateDecl>(specialization->getTemplateName().getAsTemplateDecl());
          classTemplate != nullptr)
      {
        return classTemplate->getTemplatedDecl();
      }
    }

    return nullptr;
  }

  QualType substituteClassParameter(QualType owner, QualType type)
  {
    auto const* parameter = type->getAs<TemplateTypeParmType>();

    if (parameter == nullptr)
    {
      return type;
    }

    auto const* specialization = owner.getCanonicalType()->getAs<TemplateSpecializationType>();
    auto const* primary = specialization != nullptr ? specialization->getTemplateName().getAsTemplateDecl() : nullptr;
    return primary != nullptr && primary->getTemplateParameters()->getDepth() == parameter->getDepth()
             ? typeArgumentAt(specialization->template_arguments(), parameter->getIndex())
             : QualType{};
  }

  bool hasInitializerListConstructor(CXXRecordDecl const& record)
  {
    auto const* definition = record.getDefinition();

    // ctors() omits constructor templates, which can also win list-initialization overload resolution.
    return definition != nullptr &&
           llvm::any_of(definition->decls(),
                        [](Decl const* member)
                        {
                          // An unresolved 'using Base<T>::Base' may also inherit a list constructor.
                          if (auto const* usingDecl = dyn_cast<UnresolvedUsingValueDecl>(member); usingDecl != nullptr)
                          {
                            return usingDecl->getDeclName().getNameKind() == DeclarationName::CXXConstructorName;
                          }

                          if (auto const* inherited = dyn_cast<ConstructorUsingShadowDecl>(member);
                              inherited != nullptr)
                          {
                            member = inherited->getTargetDecl();
                          }

                          auto const* ctor = dyn_cast_or_null<CXXConstructorDecl>(member->getAsFunction());
                          return ctor != nullptr && ctor->getNumParams() != 0 && ctor->getMinRequiredArguments() <= 1 &&
                                 isInitializerList(ctor->getParamDecl(0)->getType());
                        });
  }

  namespace
  {
    bool hasFixedBinding(QualType type)
    {
      return type->isReferenceType() ||
             (type->isPointerType() && type.isConstQualified() && !type.isVolatileQualified());
    }

    // Also looks into types, as in decltype(x), and into lambdas.
    class ReferenceVisitor final : public RecursiveASTVisitor<ReferenceVisitor>
    {
    public:
      explicit ReferenceVisitor(VarDecl const& variable)
        : _variable{variable}
      {
      }

      bool VisitDeclRefExpr(DeclRefExpr* expr)
      {
        auto const* reference = expr;

        while (reference != nullptr)
        {
          if (declaresSameEntity(reference->getDecl(), &_variable))
          {
            return false;
          }

          // Follow references and constant pointers to earlier declarations at most once.
          auto const* alias = dyn_cast<VarDecl>(reference->getDecl());

          if (alias == nullptr || isa<ParmVarDecl>(alias) || !hasFixedBinding(alias->getType()) ||
              !_aliases.insert(alias->getCanonicalDecl()).second)
          {
            break;
          }

          auto const* init = alias->getAnyInitializer();

          if (auto const* list = dyn_cast_or_null<InitListExpr>(init); list != nullptr && list->isTransparent())
          {
            init = list->getInit(0);
          }

          init = init != nullptr ? init->IgnoreParenImpCasts() : nullptr;

          if (auto const* address = dyn_cast_or_null<UnaryOperator>(init);
              address != nullptr && address->getOpcode() == UO_AddrOf)
          {
            init = address->getSubExpr()->IgnoreParenImpCasts();
          }

          reference = dyn_cast_or_null<DeclRefExpr>(init);
        }

        return true;
      }

    private:
      VarDecl const& _variable;
      llvm::SmallPtrSet<VarDecl const*, 4> _aliases;
    };

    // Looks for an unqualified name in a type. Before '::', a name can only mean a type or a namespace.
    class NameVisitor final : public RecursiveASTVisitor<NameVisitor>
    {
    public:
      NameVisitor(DeclarationName name, ASTContext const& context)
        : _name{name}, _context{context}
      {
      }

      bool TraverseNestedNameSpecifierLoc(NestedNameSpecifierLoc qualifier)
      {
        if (auto const type = qualifier.getAsTypeLoc(); !type.isNull())
        {
          _qualifiers.insert(type.getOpaqueData());
        }

        return RecursiveASTVisitor::TraverseNestedNameSpecifierLoc(qualifier);
      }

      bool TraverseTemplateArgumentLoc(TemplateArgumentLoc const& argument)
      {
        auto const kind = argument.getArgument().getKind();
        bool const isTemplate = kind == TemplateArgument::Template || kind == TemplateArgument::TemplateExpansion;
        auto const* declaration =
          isTemplate ? argument.getArgument().getAsTemplateOrTemplatePattern().getAsTemplateDecl() : nullptr;
        return (declaration == nullptr || argument.getTemplateQualifierLoc().hasQualifier() ||
                declaration->getDeclName() != _name) &&
               RecursiveASTVisitor::TraverseTemplateArgumentLoc(argument);
      }

      bool VisitConceptReference(ConceptReference* reference)
      {
        return reference->getNestedNameSpecifierLoc().hasQualifier() ||
               reference->getNamedConcept()->getDeclName() != _name;
      }

      bool VisitTypeLoc(TypeLoc type)
      {
        // A type such as T* starts with the name of T.
        if (type.getPrefix() || !type.getNextTypeLoc().isNull() || _qualifiers.contains(type.getOpaqueData()))
        {
          return true;
        }

        auto buffer = SmallString<32>{};
        return Lexer::getSpelling(
                 type.getNonElaboratedBeginLoc(), buffer, _context.getSourceManager(), _context.getLangOpts()) !=
               _name.getAsString();
      }

      bool VisitDeclRefExpr(DeclRefExpr* reference)
      {
        return reference->hasQualifier() || reference->getDecl()->getDeclName() != _name;
      }

      bool VisitUnresolvedLookupExpr(UnresolvedLookupExpr* reference)
      {
        return reference->getQualifierLoc().hasQualifier() || reference->getName() != _name;
      }

      bool VisitUnresolvedMemberExpr(UnresolvedMemberExpr* member)
      {
        return !member->isImplicitAccess() || member->getQualifierLoc().hasQualifier() || member->getName() != _name;
      }

      bool VisitSizeOfPackExpr(SizeOfPackExpr* size) { return size->getPack()->getDeclName() != _name; }

      bool VisitMemberExpr(MemberExpr* member)
      {
        return !member->isImplicitAccess() || member->hasQualifier() || member->getMemberDecl()->getDeclName() != _name;
      }

    private:
      DeclarationName _name;
      ASTContext const& _context;
      llvm::SmallPtrSet<void const*, 4> _qualifiers;
    };
  } // namespace

  bool containsReferenceTo(VarDecl const& variable, Stmt const& statement)
  {
    // The visitor takes a mutable statement, but does not change it.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
    return !ReferenceVisitor{variable}.TraverseStmt(const_cast<Stmt*>(&statement));
  }

  bool containsOwnName(VarDecl const& variable)
  {
    return !NameVisitor{variable.getDeclName(), variable.getASTContext()}.TraverseTypeLoc(
      variable.getTypeSourceInfo()->getTypeLoc());
  }

  bool canSuggestBraces(QualType type, Expr const& initializer)
  {
    auto const* construct = dyn_cast<CXXConstructExpr>(initializer.IgnoreImplicit());
    auto const* record = construct != nullptr ? construct->getConstructor()->getParent() : type->getAsCXXRecordDecl();
    auto const arguments = initializationArguments(initializer);

    // It also applies if no list constructor accepts the argument.
    return record == nullptr || arguments.empty() || !hasInitializerListConstructor(*record) ||
           (type->getContainedDeducedType() == nullptr && arguments.size() == 1 &&
            !arguments.front()->getType()->isIntegerType());
  }

  bool canExtendTemporary(Expr const& initializer)
  {
    if (isa<MaterializeTemporaryExpr>(initializer))
    {
      return true;
    }

    if (auto const* member = dyn_cast<CXXDefaultInitExpr>(&initializer); member != nullptr)
    {
      return canExtendTemporary(*member->getExpr());
    }

    // A function receives its arguments only for the duration of the call, and a loaded value does not refer to them.
    auto const* cast = dyn_cast<CastExpr>(&initializer);
    return !isa<CallExpr, CXXConstructExpr, LambdaExpr>(initializer) &&
           (cast == nullptr || cast->getCastKind() != CK_LValueToRValue) &&
           llvm::any_of(initializer.children(),
                        [](Stmt const* child)
                        {
                          auto const* operand = dyn_cast_or_null<Expr>(child);
                          return operand != nullptr && canExtendTemporary(*operand);
                        });
  }

  namespace
  {
    // A call can affect the value of another argument even if that argument only reads a variable.
    struct ArgumentOrder final
    {
      bool hasEffect = false;
      bool hasRuntimeArgument = false;

      bool hasConflict(Expr const& argument, ASTContext const& context, bool unknownConversion = false)
      {
        bool const effect = unknownConversion || argument.HasSideEffects(context);

        if (!effect && !argument.isInstantiationDependent() && argument.isPRValue() && argument.isEvaluatable(context))
        {
          return false;
        }

        bool const conflict = hasEffect || (effect && hasRuntimeArgument);
        hasEffect |= effect;
        hasRuntimeArgument = true;
        return conflict;
      }
    };

    // Whether the type can be arithmetic in some instantiation.
    bool canBeArithmetic(QualType type)
    {
      return type->isArithmeticType() ||
             (type->isDependentType() && !type->isPointerType() && !type->isMemberPointerType() &&
              !type->isArrayType() && !type->isFunctionType() && sourceKnownRecord(type) == nullptr);
    }

    bool canNarrowInTemplate(Expr const& argument, QualType target, ASTContext const& context)
    {
      return canBeArithmetic(target) && !ASTContext::hasSameUnqualifiedType(argument.getType(), target) &&
             (argument.isTypeDependent() || target->isDependentType() || argument.isValueDependent() ||
              !argument.isCXX11ConstantExpr(context));
    }

    // The type of a parameter that the constructor of the class template declares as T, seen from a use of the
    // template. Null if the constructor deduces the type.
    QualType parameterTypeAt(QualType owner, FunctionTemplateDecl const* pattern, ParmVarDecl const& parameter)
    {
      auto const parameterType = parameter.getType().getNonReferenceType();
      auto const* templateType = parameterType->getAs<TemplateTypeParmType>();

      if (templateType != nullptr && pattern != nullptr && templateType->getDepth() == pattern->getTemplateDepth())
      {
        return {};
      }

      auto const argument = substituteClassParameter(owner, parameterType);
      return argument.isNull() ? parameterType : argument;
    }

    Expr const* defaultArgument(ParmVarDecl const& parameter)
    {
      if (parameter.hasUnparsedDefaultArg())
      {
        return nullptr;
      }

      return parameter.hasUninstantiatedDefaultArg() ? parameter.getUninstantiatedDefaultArg()
                                                     : parameter.getDefaultArg();
    }

    bool needsParensForConstructor(QualType type,
                                   Decl const& member,
                                   llvm::ArrayRef<Expr*> arguments,
                                   ASTContext const& context)
    {
      auto const* inherited = dyn_cast<ConstructorUsingShadowDecl>(&member);
      auto const* declaration = inherited != nullptr ? inherited->getTargetDecl() : &member;
      auto const* pattern = dyn_cast<FunctionTemplateDecl>(declaration);
      auto const* constructor =
        dyn_cast<CXXConstructorDecl>(pattern != nullptr ? pattern->getTemplatedDecl() : declaration);

      if (constructor == nullptr || constructor->getMinRequiredArguments() > arguments.size() ||
          (arguments.size() > constructor->getNumParams() && !constructor->isVariadic() &&
           !llvm::any_of(
             constructor->parameters(), [](ParmVarDecl const* parameter) { return parameter->isParameterPack(); })))
      {
        return false;
      }

      auto order = ArgumentOrder{};

      for (auto const index : llvm::seq(std::max(arguments.size(), constructor->param_size())))
      {
        auto const* parameter = index < constructor->param_size() ? constructor->parameters()[index] : nullptr;
        bool const written = index < arguments.size();

        if (!written && !parameter->hasDefaultArg())
        {
          continue;
        }

        auto const* argument = written ? arguments[index] : defaultArgument(*parameter);
        auto const target = parameter != nullptr ? parameterTypeAt(type, pattern, *parameter) : QualType{};
        auto const source = argument != nullptr ? argument->getType() : QualType{};

        if (source.isNull() || (written && !target.isNull() && canNarrowInTemplate(*argument, target, context)))
        {
          return true;
        }

        // Before overload resolution, conversion to or from a class can itself call user code.
        bool const conversion = source.isVolatileQualified() || (!target.isNull() && !target->isScalarType()) ||
                                (!source->isScalarType() && !source->isArrayType() && !source->isFunctionType());

        if (order.hasConflict(*argument, context, conversion))
        {
          return true;
        }
      }

      return false;
    }
  } // namespace

  bool canChangeArgumentOrder(CXXConstructExpr const& call, ASTContext const& context)
  {
    auto order = ArgumentOrder{};
    return call.getNumArgs() > 1 &&
           llvm::any_of(call.arguments(),
                        [&](Expr const* argument)
                        {
                          auto const* omitted = dyn_cast<CXXDefaultArgExpr>(argument);
                          return order.hasConflict(omitted != nullptr ? *omitted->getExpr() : *argument, context);
                        });
  }

  bool needsParenthesesInTemplate(QualType type, ParenListExpr const* list, ASTContext const& context)
  {
    auto const arguments = list != nullptr ? list->exprs() : ArrayRef<Expr*>{};

    if (llvm::any_of(arguments, [](Expr const* argument) { return isa<PackExpansionExpr>(argument); }))
    {
      return true;
    }

    auto const* record = sourceKnownRecord(type);

    if (record == nullptr)
    {
      return arguments.size() == 1 && canNarrowInTemplate(*arguments[0], type, context);
    }

    auto const* definition = record->getDefinition();
    return definition != nullptr &&
           llvm::any_of(definition->decls(),
                        [&](Decl const* member)
                        { return needsParensForConstructor(type, *member, arguments, context); });
  }

  bool canUseBracesInTemplate(QualType type, Expr const& initializer, ASTContext const& context)
  {
    auto const* list = dyn_cast<ParenListExpr>(initializer.IgnoreImplicit());
    auto const* record = type->getAsCXXRecordDecl();
    return list != nullptr && record != nullptr && record->hasDefinition() && !record->isAggregate() &&
           !hasInitializerListConstructor(*record) && !needsParenthesesInTemplate(type, list, context);
  }
} // namespace clang::tidy::aobus
