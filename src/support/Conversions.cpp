// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "Conversions.h"

#include <clang/AST/APValue.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/APFloat.h>
#include <llvm/ADT/APSInt.h>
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

    // Conversion to a class allows only a standard conversion to its constructor's parameter.
    bool canPassToConstructor(QualType source, QualType parameter)
    {
      auto const* record = source->getAsCXXRecordDecl();

      if (auto const* specialization = parameter->getAs<TemplateSpecializationType>();
          specialization != nullptr && parameter->isDependentType())
      {
        auto const* primary =
          dyn_cast_or_null<ClassTemplateDecl>(specialization->getTemplateName().getAsTemplateDecl());
        return primary == nullptr || (record != nullptr && isSpecializationOrDerived(*record, *primary));
      }

      if (parameter->isDependentType() || source->isDependentType())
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

    Expr const* conversionSource(Expr const& converted)
    {
      auto const* expression = &converted;

      for (;;)
      {
        expression = expression->IgnoreParens();

        if (auto const* temporary = dyn_cast<MaterializeTemporaryExpr>(expression); temporary != nullptr)
        {
          expression = temporary->getSubExpr();
        }
        else if (auto const* full = dyn_cast<FullExpr>(expression); full != nullptr)
        {
          expression = full->getSubExpr();
        }
        else if (auto const* cast = dyn_cast<ImplicitCastExpr>(expression);
                 // Only the standard conversion after a user-defined one can narrow.
                 cast != nullptr && cast->getCastKind() != CK_UserDefinedConversion &&
                 cast->getCastKind() != CK_ConstructorConversion)
        {
          expression = cast->getSubExpr();
        }
        else
        {
          return expression;
        }
      }
    }

    bool canHoldInteger(llvm::APSInt const& value, QualType target, ASTContext const& context)
    {
      auto const width = context.getIntWidth(target);
      auto result = value.extOrTrunc(width);
      result.setIsSigned(target->isSignedIntegerOrEnumerationType());
      return llvm::APSInt::isSameValue(value, result);
    }

    bool canHoldFloating(llvm::APSInt const& value, QualType target, ASTContext const& context)
    {
      auto result = llvm::APFloat{context.getFloatTypeSemantics(target)};
      auto const status = result.convertFromAPInt(value, value.isSigned(), llvm::APFloat::rmNearestTiesToEven);
      return status == llvm::APFloat::opOK;
    }

    bool canRepresentInteger(Expr const& source, QualType target, ASTContext const& context)
    {
      QualType const type = source.getType();

      // A promotion never narrows, although the type of an enumeration can be wider than its values.
      if (auto const* enumeration = type->getAsEnumDecl();
          enumeration != nullptr && ASTContext::hasSameUnqualifiedType(enumeration->getPromotionType(), target))
      {
        return true;
      }

      auto const* field = source.getSourceBitField();
      auto const width = field != nullptr && !field->getBitWidth()->isValueDependent() ? field->getBitWidthValue()
                                                                                       : context.getIntWidth(type);
      auto const targetWidth = context.getIntWidth(target);

      if (type->isSignedIntegerOrEnumerationType())
      {
        return target->isSignedIntegerOrEnumerationType() && targetWidth >= width;
      }

      return targetWidth > width || (targetWidth == width && !target->isSignedIntegerOrEnumerationType());
    }
  } // namespace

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

  bool canConvertImplicitly(Expr const& source, QualType target, ASTContext const& context)
  {
    // isNullPointerConstant() takes a mutable context, but only inspects it.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
    auto& mutableContext = const_cast<ASTContext&>(context);
    return canConvertImplicitly(source.getType(), target) ||
           (source.isNullPointerConstant(mutableContext, Expr::NPC_ValueDependentIsNull) != Expr::NPCK_NotNull &&
            canConvertImplicitly(context.NullPtrTy, target));
  }

  bool isNarrowingConversion(Expr const& converted, ASTContext const& context)
  {
    auto const& source = *conversionSource(converted);
    QualType const type = valueType(source.getType());
    QualType const target = valueType(converted.getType());

    if (type == target || type->isDependentType())
    {
      return false;
    }

    if (target->isBooleanType() && !type->isArithmeticType())
    {
      return type->isAnyPointerType() || type->isArrayType() || type->isFunctionType() || type->isMemberPointerType() ||
             type->isNullPtrType();
    }

    bool const fromInteger = type->isIntegralOrUnscopedEnumerationType();

    if ((!fromInteger && !type->isRealFloatingType()) ||
        (!target->isIntegralType(context) && !target->isRealFloatingType()))
    {
      return false;
    }

    if (!fromInteger && !target->isRealFloatingType())
    {
      return true;
    }

    if (fromInteger ? target->isIntegralType(context) && canRepresentInteger(source, target, context)
                    : context.getFloatingTypeOrder(type, target) <= 0)
    {
      return false;
    }

    // Other conversions are allowed for constants whose value survives.
    auto value = APValue{};

    if (source.isValueDependent() || !source.isCXX11ConstantExpr(context, &value))
    {
      return true;
    }

    if (value.isInt())
    {
      return target->isRealFloatingType() ? !canHoldFloating(value.getInt(), target, context)
                                          : !canHoldInteger(value.getInt(), target, context);
    }

    if (!value.isFloat())
    {
      return true;
    }

    auto result = value.getFloat();
    bool losesInfo = false;
    auto const status =
      result.convert(context.getFloatTypeSemantics(target), llvm::APFloat::rmNearestTiesToEven, &losesInfo);
    return (status & llvm::APFloat::opOverflow) != 0;
  }
} // namespace clang::tidy::aobus
