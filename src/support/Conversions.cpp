// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "Conversions.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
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
      if (auto const* specialization = type->getAs<TemplateSpecializationType>(); specialization != nullptr)
      {
        return dyn_cast_or_null<ClassTemplateDecl>(specialization->getTemplateName().getAsTemplateDecl());
      }

      auto const* record = dyn_cast_or_null<ClassTemplateSpecializationDecl>(type->getAsCXXRecordDecl());
      return record != nullptr ? record->getSpecializedTemplate() : nullptr;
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

    // Whether an implicit conversion might exist. Constraints are not evaluated.
    bool canConvertImplicitly(QualType source, QualType target)
    {
      source = valueType(source);
      target = valueType(target);

      if (source->isDependentType() || target->isDependentType())
      {
        return true;
      }

      auto const* from = source->getAsCXXRecordDecl();
      auto const* to = target->getAsCXXRecordDecl();

      if (from == nullptr && to == nullptr)
      {
        return canConvertScalar(source, target);
      }

      if ((from != nullptr && !from->hasDefinition()) || (to != nullptr && !to->hasDefinition()))
      {
        return true;
      }

      return (from != nullptr && to != nullptr && isSameOrDerived(*from, *to)) ||
             (from != nullptr && hasConversionFunction(*from, target)) ||
             (to != nullptr && hasConvertingConstructor(*to, source));
    }
  } // namespace

  bool canPassArgument(QualType source, QualType parameter)
  {
    source = valueType(source);
    parameter = valueType(parameter);

    if (!source->isDependentType() && !parameter->isDependentType())
    {
      return canConvertImplicitly(source, parameter);
    }

    auto const* target = parameter->isDependentType() ? nullptr : parameter->getAsCXXRecordDecl();
    return canPassToConstructor(source, parameter) ||
           (target != nullptr && target->hasDefinition() && hasConvertingConstructor(*target, source));
  }
} // namespace clang::tidy::aobus
