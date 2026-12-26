// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "Conversions.h"

#include "ClassFinder.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLExtras.h>

namespace clang::tidy::aobus
{
  namespace
  {
    QualType valueType(QualType type)
    {
      return type.getNonReferenceType().getCanonicalType().getUnqualifiedType();
    }

    bool isSameOrDerived(CXXRecordDecl const& source, CXXRecordDecl const& target)
    {
      return declaresSameEntity(&source, &target) || (source.hasDefinition() && source.isDerivedFrom(&target));
    }

    // Conversions between types other than classes.
    bool canConvertScalar(QualType source, QualType target)
    {
      if (source == target || source->isDependentType() || target->isDependentType())
      {
        return true;
      }

      bool const isAddress = source->isAnyPointerType() || source->isArrayType() || source->isFunctionType() ||
                             source->isMemberPointerType();

      if (target->isEnumeralType() || source->isScopedEnumeralType())
      {
        return false;
      }

      if (target->isArithmeticType())
      {
        return target->isBooleanType() ? isAddress || source->isArithmeticType()
                                       : !isAddress && !source->isNullPtrType();
      }

      // The type does not show whether the source is a null pointer constant.
      return !target->isAnyPointerType() || !source->isArithmeticType();
    }

    bool isSpecializationOrDerived(CXXRecordDecl const& source, TemplateDecl const& primary)
    {
      auto const isSpecialization = [&primary](CXXRecordDecl const* record)
      {
        auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(record);
        return specialization != nullptr && declaresSameEntity(specialization->getSpecializedTemplate(), &primary);
      };
      return isSpecialization(&source) || !source.hasDefinition() || source.hasAnyDependentBases() ||
             !source.forallBases([&](CXXRecordDecl const* base) { return !isSpecialization(base); });
    }

    ClassTemplateDecl const* classTemplateOf(QualType type)
    {
      return dyn_cast_or_null<ClassTemplateDecl>(getSpecialization(type).declaration);
    }

    // Conversion to a class allows only a standard conversion to its constructor's parameter.
    bool canPassToConstructor(QualType source, QualType parameter)
    {
      auto const* record = source->getAsCXXRecordDecl();
      auto const* primary = classTemplateOf(parameter);

      if (auto const* pattern = classTemplateOf(source); source->isDependentType() && pattern != nullptr)
      {
        return primary != nullptr ? declaresSameEntity(primary, pattern) : parameter->isDependentType();
      }

      if (parameter->isDependentType())
      {
        return primary == nullptr || source->isDependentType() ||
               (record != nullptr && isSpecializationOrDerived(*record, *primary));
      }

      if (source->isDependentType())
      {
        return true;
      }

      if (auto const* target = parameter->getAsCXXRecordDecl(); record != nullptr || target != nullptr)
      {
        return record != nullptr && target != nullptr && isSameOrDerived(*record, *target);
      }

      return canConvertScalar(source, parameter);
    }

    bool hasConvertingConstructor(CXXRecordDecl const& target, QualType source)
    {
      return target.hasInheritedConstructor() ||
             llvm::any_of(target.decls(),
                          [&](Decl const* member)
                          {
                            auto const* constructor = dyn_cast_or_null<CXXConstructorDecl>(member->getAsFunction());

                            if (constructor == nullptr || constructor->getNumParams() == 0 ||
                                !constructor->isConvertingConstructor(false))
                            {
                              return false;
                            }

                            auto const* parameter = constructor->getParamDecl(0);
                            return (constructor->getMinRequiredArguments() <= 1 || parameter->isParameterPack()) &&
                                   canPassToConstructor(source, valueType(parameter->getType()));
                          });
    }

    bool hasConversionFunction(CXXRecordDecl const& source, QualType target)
    {
      return llvm::any_of(source.getVisibleConversionFunctions(),
                          [&](NamedDecl const* member)
                          {
                            auto const* conversion =
                              dyn_cast_or_null<CXXConversionDecl>(member->getUnderlyingDecl()->getAsFunction());

                            if (conversion == nullptr || conversion->isExplicit())
                            {
                              return false;
                            }

                            QualType const result = valueType(conversion->getConversionType());
                            auto const* from = result->getAsCXXRecordDecl();
                            auto const* to = target->getAsCXXRecordDecl();

                            if (result->isDependentType() || (from == nullptr && to == nullptr))
                            {
                              return canConvertScalar(result, target);
                            }

                            return from != nullptr && to != nullptr && isSameOrDerived(*from, *to);
                          });
    }
  } // namespace

  bool canPassArgument(QualType source, QualType parameter)
  {
    source = valueType(source);
    parameter = valueType(parameter);
    auto const* target = parameter->isDependentType() ? nullptr : parameter->getAsCXXRecordDecl();

    if (source->isDependentType() || parameter->isDependentType())
    {
      return canPassToConstructor(source, parameter) ||
             (target != nullptr && target->hasDefinition() && hasConvertingConstructor(*target, source));
    }

    auto const* record = source->getAsCXXRecordDecl();

    if (record == nullptr && target == nullptr)
    {
      return canConvertScalar(source, parameter);
    }

    if ((record != nullptr && !record->hasDefinition()) || (target != nullptr && !target->hasDefinition()))
    {
      return true;
    }

    return (record != nullptr && target != nullptr && isSameOrDerived(*record, *target)) ||
           (record != nullptr && hasConversionFunction(*record, parameter)) ||
           (target != nullptr && hasConvertingConstructor(*target, source));
  }

  bool canPassArgument(Expr const& argument, QualType parameter, ASTContext& context)
  {
    auto const source = argument.getType();
    parameter = valueType(parameter);

    if (source->isIntegerType())
    {
      bool const isNull = argument.isNullPointerConstant(context, Expr::NPC_ValueDependentIsNull) != Expr::NPCK_NotNull;

      if (parameter->isAnyPointerType() || parameter->isMemberPointerType() || parameter->isNullPtrType())
      {
        return isNull;
      }

      // A converting constructor can also take a pointer.
      return canPassArgument(source, parameter) || (isNull && canPassArgument(context.NullPtrTy, parameter));
    }

    if (canPassArgument(source, parameter))
    {
      return true;
    }

    auto const* pattern = source->isDependentType() ? classTemplateOf(source) : nullptr;

    if (pattern == nullptr)
    {
      return false;
    }

    auto const& record = *pattern->getTemplatedDecl();

    if (auto const* primary = classTemplateOf(parameter); primary != nullptr)
    {
      return isSpecializationOrDerived(record, *primary);
    }

    auto const* target = parameter->getAsCXXRecordDecl();
    return target != nullptr &&
           (!record.hasDefinition() || record.hasAnyDependentBases() || isSameOrDerived(record, *target));
  }
} // namespace clang::tidy::aobus
