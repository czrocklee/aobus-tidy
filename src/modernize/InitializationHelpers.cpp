// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "InitializationHelpers.h"

#include "support/Conversions.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/Specifiers.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLFunctionalExtras.h>

namespace clang::tidy::aobus
{
  namespace
  {
    // Calls the function with each type E for which T{x} considers a constructor from initializer_list<E>.
    bool hasListConstructor(CXXRecordDecl const& record, llvm::function_ref<bool(QualType)> predicate)
    {
      auto const* definition = record.getDefinition();

      // ctors() omits constructor templates, which can also win list-initialization overload resolution.
      return definition != nullptr &&
             llvm::any_of(
               definition->decls(),
               [&](Decl const* member)
               {
                 if (auto const* inherited = dyn_cast<ConstructorUsingShadowDecl>(member); inherited != nullptr)
                 {
                   member = inherited->getTargetDecl();
                 }

                 auto const* ctor = dyn_cast_or_null<CXXConstructorDecl>(member->getAsFunction());

                 if (ctor == nullptr || ctor->getNumParams() == 0 || ctor->getMinRequiredArguments() > 1)
                 {
                   return false;
                 }

                 QualType const type = ctor->getParamDecl(0)->getType().getNonReferenceType().getCanonicalType();
                 auto const* first = sourceKnownRecord(type);

                 if (first == nullptr || !first->isInStdNamespace() || first->getName() != "initializer_list")
                 {
                   return false;
                 }

                 if (auto const* list = dyn_cast<ClassTemplateSpecializationDecl>(first); list != nullptr)
                 {
                   return predicate(list->getTemplateArgs()[0].getAsType());
                 }

                 auto const* list = type->getAs<TemplateSpecializationType>();
                 return list == nullptr || list->template_arguments().empty() ||
                        predicate(list->template_arguments()[0].getAsType());
               });
    }

    // Aggregate initialization copy-initializes a member without an initializer from {}.
    bool canInitializeMemberFromEmptyBraces(QualType type)
    {
      if (type->isReferenceType())
      {
        return false;
      }

      auto const* record = type->getBaseElementTypeUnsafe()->getAsCXXRecordDecl();
      return record == nullptr || !record->hasDefinition() ||
             (canInitializeFromEmptyBraces(*record) &&
              llvm::none_of(record->ctors(),
                            [](CXXConstructorDecl const* ctor)
                            { return ctor->isDefaultConstructor() && ctor->isExplicit(); }));
    }

    bool isAccessibleBase(CXXBaseSpecifier const& base)
    {
      auto const* record = base.getType()->getAsCXXRecordDecl();

      if (record == nullptr || !record->hasDefinition())
      {
        return false;
      }

      auto const* destructor = record->getDestructor();
      return (destructor == nullptr || destructor->getAccess() == AS_public) &&
             (record->isAggregate() ||
              llvm::none_of(record->ctors(),
                            [](CXXConstructorDecl const* ctor)
                            { return ctor->isDefaultConstructor() && ctor->getAccess() != AS_public; })) &&
             canInitializeMemberFromEmptyBraces(base.getType());
    }

    bool isWrittenArgument(Expr const* argument)
    {
      return !argument->isDefaultArgument();
    }

    bool canConstructWithBraces(QualType type, CXXConstructExpr const& construct, ASTContext const& context)
    {
      auto const& record = *construct.getConstructor()->getParent();
      auto const arguments = ArrayRef{construct.getArgs(), construct.getNumArgs()}.take_while(isWrittenArgument);

      if (arguments.empty())
      {
        return canInitializeFromEmptyBraces(record);
      }

      if (llvm::any_of(arguments,
                       [&](Expr const* argument)
                       { return isBracedList(*argument) || isNarrowingConversion(*argument, context); }))
      {
        return false;
      }

      auto const& source = *arguments.front()->IgnoreUnlessSpelledInSource();

      if (record.isAggregate())
      {
        // Only a copy skips the members. Anything convertible to the aggregate could initialize the first one.
        auto const* from = source.getType()->getAsCXXRecordDecl();
        return arguments.size() == 1 && from != nullptr &&
               (declaresSameEntity(from, &record) || (from->hasDefinition() && from->isDerivedFrom(&record)));
      }

      if (!hasInitializerListConstructor(record))
      {
        return true;
      }

      // Deduction prefers list constructors too: std::vector{list} holds one list.
      // Even a class argument can select a size_type overload.
      return type->getContainedDeducedType() == nullptr && arguments.size() == 1 &&
             !arguments.front()->getType()->isIntegerType() &&
             !hasListConstructor(
               record, [&](QualType element) { return canConvertImplicitly(source, element, context); });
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

  bool hasInitializerListConstructor(CXXRecordDecl const& record)
  {
    return hasListConstructor(record, [](QualType) { return true; });
  }

  bool containsReferenceTo(VarDecl const& variable, Stmt const& statement)
  {
    auto const* reference = dyn_cast<DeclRefExpr>(&statement);
    return (reference != nullptr && reference->getDecl() == &variable) ||
           llvm::any_of(statement.children(),
                        [&](Stmt const* child) { return child != nullptr && containsReferenceTo(variable, *child); });
  }

  bool isBracedList(Expr const& argument)
  {
    auto const* expression = argument.IgnoreImplicit();

    if (auto const* construct = dyn_cast<CXXConstructExpr>(expression); construct != nullptr)
    {
      return construct->isListInitialization() && !isa<CXXTemporaryObjectExpr>(construct);
    }

    return isa<InitListExpr, CXXStdInitializerListExpr>(expression);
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

  bool canInitializeFromEmptyBraces(CXXRecordDecl const& record)
  {
    auto const* definition = record.getDefinition();

    if (definition == nullptr || !definition->isAggregate())
    {
      return definition != nullptr;
    }

    return llvm::all_of(definition->bases(), isAccessibleBase) &&
           (definition->isUnion() || llvm::all_of(definition->fields(),
                                                  [](FieldDecl const* field)
                                                  {
                                                    return field->hasInClassInitializer() ||
                                                           field->isUnnamedBitField() ||
                                                           canInitializeMemberFromEmptyBraces(field->getType());
                                                  }));
  }

  namespace
  {
    bool canNarrowInTemplate(Expr const& argument, QualType target, ASTContext const& context)
    {
      return target->isArithmeticType() &&
             (argument.isTypeDependent() || (!ASTContext::hasSameUnqualifiedType(argument.getType(), target) &&
                                             (argument.isValueDependent() || !argument.isCXX11ConstantExpr(context))));
    }

    bool canNarrowForConstructor(Decl const& member, llvm::ArrayRef<Expr*> arguments, ASTContext const& context)
    {
      auto const* pattern = dyn_cast<FunctionTemplateDecl>(&member);
      auto const* constructor =
        dyn_cast<CXXConstructorDecl>(pattern != nullptr ? pattern->getTemplatedDecl() : &member);
      return constructor != nullptr && constructor->getMinRequiredArguments() <= arguments.size() &&
             llvm::any_of(llvm::zip(arguments, constructor->parameters()),
                          [&](auto const& pair)
                          {
                            auto const& [argument, parameter] = pair;
                            return canNarrowInTemplate(*argument, parameter->getType().getNonReferenceType(), context);
                          });
    }
  } // namespace

  bool canNarrowInTemplate(QualType type, ParenListExpr const& list, ASTContext const& context)
  {
    auto const arguments = list.exprs();
    auto const* record = sourceKnownRecord(type);

    if (record == nullptr)
    {
      return arguments.size() == 1 && canNarrowInTemplate(*arguments[0], type, context);
    }

    return record->hasDefinition() &&
           llvm::any_of(
             record->decls(), [&](Decl const* member) { return canNarrowForConstructor(*member, arguments, context); });
  }

  bool canUseBraces(QualType type, Expr const& initializer, ASTContext const& context)
  {
    auto const* expression = initializer.IgnoreImplicit();

    if (auto const* list = dyn_cast<ParenListExpr>(expression); list != nullptr)
    {
      auto const* record = type->getAsCXXRecordDecl();
      return record != nullptr && record->hasDefinition() && !record->isAggregate() &&
             !hasInitializerListConstructor(*record) && !canNarrowInTemplate(type, *list, context);
    }

    auto const* construct = dyn_cast<CXXConstructExpr>(expression);

    if (type->isReferenceType())
    {
      return construct == nullptr && !isBracedList(initializer) && !isNarrowingConversion(initializer, context);
    }

    if (auto const* list = dyn_cast<CXXParenListInitExpr>(expression); list != nullptr)
    {
      auto const* record = type->getAsCXXRecordDecl();
      return (record == nullptr || canInitializeFromEmptyBraces(*record)) && !canExtendTemporary(*list) &&
             llvm::none_of(list->getUserSpecifiedInitExprs(),
                           [&](Expr const* argument)
                           { return isBracedList(*argument) || isNarrowingConversion(*argument, context); });
    }

    if (construct != nullptr)
    {
      return canConstructWithBraces(type, *construct, context);
    }

    auto const* record = type->getAsCXXRecordDecl();

    if (record == nullptr)
    {
      return !isBracedList(initializer) && !isNarrowingConversion(initializer, context);
    }

    // Copy elision can leave only a conversion call. Braces would convert its source to a member or an element.
    return record->hasDefinition() && !record->isAggregate() && !hasInitializerListConstructor(*record);
  }
} // namespace clang::tidy::aobus
