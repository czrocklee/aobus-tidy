// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseCtadCheck.h"

#include "DeductionCandidates.h"
#include "InitializationHelpers.h"
#include "support/QualifiedNames.h"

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
#include <clang/AST/NestedNameSpecifier.h> // NOLINT(misc-include-cleaner) -- inline location accessors
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/Lexer.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/StringRef.h>

#include <algorithm>
#include <cstdint>
#include <string>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    TemplateSpecializationTypeLoc getExplicitTemplateTypeLoc(TypeLoc typeLoc)
    {
      return typeLoc.getUnqualifiedLoc().getAs<TemplateSpecializationTypeLoc>();
    }

    std::string getTemplateName(TemplateSpecializationTypeLoc const& tsLoc)
    {
      if (auto const* tst = tsLoc.getTypePtr(); tst != nullptr)
      {
        if (auto const* tmpl = tst->getTemplateName().getAsTemplateDecl(); tmpl != nullptr)
        {
          return tmpl->getQualifiedNameAsString();
        }
      }

      return "";
    }

    ClassTemplateSpecializationDecl const* getTemplateSpecialization(QualType type)
    {
      if (type.isNull())
      {
        return nullptr;
      }

      return dyn_cast_or_null<ClassTemplateSpecializationDecl>(type.getCanonicalType()->getAsCXXRecordDecl());
    }

    std::string getConstructedTemplateName(QualType type)
    {
      auto const* spec = getTemplateSpecialization(type);

      if (spec == nullptr)
      {
        return "";
      }

      return spec->getSpecializedTemplate()->getQualifiedNameAsString();
    }

    QualType getTemplateArgumentType(CXXConstructExpr const* construct, std::uint32_t index)
    {
      auto const* spec = getTemplateSpecialization(construct->getType());

      if (spec == nullptr)
      {
        return {};
      }

      auto const& args = spec->getTemplateArgs();

      if (args.size() <= index || args[index].getKind() != TemplateArgument::Type)
      {
        return {};
      }

      return args[index].getAsType();
    }

    bool isSequenceTemplateName(StringRef name)
    {
      return name == "std::vector" || name == "std::deque" || name == "std::list" || name == "std::forward_list" ||
             name == "std::basic_string";
    }

    bool isAlwaysUnsafeTemplateName(StringRef name)
    {
      return name == "std::optional" || name == "std::span" || name == "std::unique_ptr" || name == "std::map" ||
             name == "std::multimap" || name == "std::unordered_map" || name == "std::unordered_multimap" ||
             (name.starts_with("std::") && name.ends_with("_distribution"));
    }

    ArrayRef<Expr const*> sourceArgs(CXXConstructExpr const* construct)
    {
      return ArrayRef{construct->getArgs(), construct->getNumArgs()}.take_until(
        [](Expr const* argument) { return argument == nullptr || isa<CXXDefaultArgExpr>(argument); });
    }

    InitListExpr const* initializerElements(Expr const* argument)
    {
      auto const* list = dyn_cast<CXXStdInitializerListExpr>(argument->IgnoreImplicit());
      return list != nullptr ? dyn_cast<InitListExpr>(list->getSubExpr()->IgnoreImplicit()) : nullptr;
    }

    bool hasSameUnqualifiedCanonicalType(QualType lhs, QualType rhs)
    {
      return !lhs.isNull() && !rhs.isNull() && ASTContext::hasSameUnqualifiedType(lhs, rhs);
    }

    // Primitive template arguments stay spelled, matching the local-initialization rule
    // that writes primitive types instead of deducing them. Enums such as std::byte are
    // not primitive.
    bool isPrimitiveTemplateArgumentType(QualType type)
    {
      auto const canonical = type.getCanonicalType();
      return !canonical->isEnumeralType() && (canonical->isArithmeticType() || canonical->isAnyCharacterType());
    }

    bool hasPrimitiveWrittenTemplateArgument(TemplateSpecializationTypeLoc tsLoc)
    {
      for (std::uint32_t i = 0; i < tsLoc.getNumArgs(); ++i)
      {
        if (auto const argument = tsLoc.getArgLoc(i).getArgument();
            argument.getKind() == TemplateArgument::Type && isPrimitiveTemplateArgumentType(argument.getAsType()))
        {
          return true;
        }
      }

      return false;
    }

    bool hasPrimitiveDeducedTemplateArgument(llvm::ArrayRef<TemplateArgument> arguments)
    {
      return std::ranges::any_of(arguments,
                                 [](TemplateArgument const& argument)
                                 {
                                   if (argument.getKind() == TemplateArgument::Pack)
                                   {
                                     return hasPrimitiveDeducedTemplateArgument(argument.pack_elements());
                                   }

                                   return argument.getKind() == TemplateArgument::Type &&
                                          isPrimitiveTemplateArgumentType(argument.getAsType());
                                 });
    }

    bool isDeducedTemplateTypeLoc(TypeLoc typeLoc)
    {
      return !typeLoc.getUnqualifiedLoc().getAs<DeducedTemplateSpecializationTypeLoc>().isNull();
    }

    bool hasPrimitiveDeducedTemplateArgument(QualType type)
    {
      auto const* spec = getTemplateSpecialization(type);
      return spec != nullptr && hasPrimitiveDeducedTemplateArgument(spec->getTemplateArgs().asArray());
    }

    AST_MATCHER(QualType, hasPrimitiveDeduction)
    {
      return hasPrimitiveDeducedTemplateArgument(Node);
    }

    bool isSameTemplateArgument(TemplateArgument const& lhs, TemplateArgument const& rhs)
    {
      return lhs.getKind() == TemplateArgument::Type && rhs.getKind() == TemplateArgument::Type &&
             lhs.getAsType().getCanonicalType() == rhs.getAsType().getCanonicalType();
    }

    bool isWrapperOf(QualType type, ClassTemplateDecl const* primary, TemplateArgument const& argument)
    {
      auto const* pattern = type->getAs<TemplateSpecializationType>();

      if (pattern == nullptr || !declaresSameEntity(pattern->getTemplateName().getAsTemplateDecl(), primary))
      {
        return false;
      }

      auto const args = pattern->template_arguments();
      return args.size() == 1 && isSameTemplateArgument(args.front(), argument);
    }

    DeclContext const* enclosingContext(DynTypedNode node, ASTContext& context)
    {
      while (node.get<Decl>() == nullptr)
      {
        auto const parents = context.getParents(node);

        if (parents.empty())
        {
          return nullptr;
        }

        node = parents[0];
      }

      auto const* declaration = node.get<Decl>();
      auto const* scope = dyn_cast<DeclContext>(declaration);
      return scope != nullptr ? scope : declaration->getLexicalDeclContext();
    }

    // Inside C<T> and classes derived from it, a bare C names that specialization.
    bool isCurrentSpecialization(TemplateSpecializationTypeLoc tsLoc, DeclContext const* scope)
    {
      auto const* primary =
        dyn_cast_or_null<ClassTemplateDecl>(tsLoc.getTypePtr()->getTemplateName().getAsTemplateDecl());

      if (primary == nullptr || tsLoc.getQualifierLoc())
      {
        return false;
      }

      for (; scope != nullptr; scope = scope->getLookupParent())
      {
        if (auto const* record = dyn_cast<CXXRecordDecl>(scope);
            record != nullptr && (declaresSameEntity(record->getDescribedClassTemplate(), primary) ||
                                  isSpecializationOf(*record, *primary) || hasSpecializedBase(*record, *primary)))
        {
          return true;
        }
      }

      return false;
    }

    // C(C<T>) -> C<C<T>> can outrank copy deduction. Don't guess which of
    // several user-defined guides would win for a particular specialization.
    bool hasWrappingGuide(CXXConstructExpr const* construct,
                          ClassTemplateDecl* primary,
                          QualType source,
                          bool directInit)
    {
      auto& context = primary->getASTContext();
      auto const name = context.DeclarationNames.getCXXDeductionGuideName(primary);
      auto const visibleGuide = [&](NamedDecl const* decl, bool)
      {
        auto const* candidate = dyn_cast_or_null<CXXDeductionGuideDecl>(decl->getAsFunction());
        return candidate != nullptr && !candidate->isImplicit() && candidate->getMinRequiredArguments() <= 1 &&
                   context.getSourceManager().isBeforeInTranslationUnit(
                     candidate->getLocation(), construct->getBeginLoc())
                 ? candidate
                 : nullptr;
      };
      auto const* guide =
        llvm::find_singleton<CXXDeductionGuideDecl const>(primary->getDeclContext()->lookup(name), visibleGuide);

      if (guide == nullptr || guide->getNumParams() != 1 ||
          (!directInit && guide->getExplicitSpecifier().getKind() != ExplicitSpecKind::ResolvedFalse))
      {
        return false;
      }

      QualType const parameter = guide->getParamDecl(0)->getType();

      // Unlike const&, const volatile& cannot bind a temporary.
      if (parameter->isReferenceType() && (!parameter->isLValueReferenceType() ||
                                           parameter.getNonReferenceType().getCVRQualifiers() != Qualifiers::Const))
      {
        return false;
      }

      QualType const input = parameter.getNonReferenceType().getUnqualifiedType();
      auto const* function = guide->getDescribedFunctionTemplate();

      if (function == nullptr)
      {
        return hasSameUnqualifiedCanonicalType(input, source) &&
               hasSameUnqualifiedCanonicalType(guide->getReturnType(), construct->getType());
      }

      auto const params = function->getInjectedTemplateArgs(context);
      return !function->hasAssociatedConstraints() && params.size() == 1 &&
             isWrapperOf(input, primary, params.front()) &&
             isWrapperOf(guide->getReturnType(), primary, TemplateArgument{input}) &&
             isWrapperOf(construct->getType(), primary, TemplateArgument{source.getUnqualifiedType()});
    }

    bool isNestedCopyCandidate(CXXConstructExpr const* construct, Expr const* argument, bool directInit)
    {
      // The initializer_list argument represents all written elements, not one.
      if (construct->isStdInitListInitialization())
      {
        auto const* list = initializerElements(argument);

        if (list == nullptr || list->getNumInits() != 1)
        {
          return false;
        }

        argument = list->getInit(0);
      }

      QualType const source = argument->IgnoreUnlessSpelledInSource()->getType();
      auto const* outer = getTemplateSpecialization(construct->getType());
      auto const* inner = source->getAsCXXRecordDecl();

      if (inner == nullptr || outer == nullptr)
      {
        return false;
      }

      auto* primary = outer->getSpecializedTemplate()->getCanonicalDecl();

      // An object of a derived class also copies its base.
      return isSpecializationOf(*inner, *primary) ? !hasWrappingGuide(construct, primary, source, directInit)
                                                  : hasSpecializedBase(*inner, *primary);
    }

    bool isSizeOrCopyConstructor(CXXConstructExpr const* construct, StringRef templateName, bool directInit)
    {
      auto const args = sourceArgs(construct);
      auto const count = args.size();

      if (count != 1 && count != 2)
      {
        return false;
      }

      auto const* first = args.front();
      auto const firstType = first->IgnoreImplicit()->getType();

      if (count == 1 && (hasSameUnqualifiedCanonicalType(firstType, construct->getType()) ||
                         isNestedCopyCandidate(construct, first, directInit)))
      {
        return true;
      }

      if (isSequenceTemplateName(templateName) && firstType->isIntegerType())
      {
        return count == 1 ? !construct->isStdInitListInitialization() : !construct->isListInitialization();
      }

      return count == 2 && (firstType->isPointerType() || firstType->isNullPtrType()) &&
             args[1]->IgnoreImplicit()->getType()->isIntegerType();
    }

    // Sema gives {args...} the parameter's type, even building a constructor call
    // for a non-aggregate. Only a spelled T{args...} supplies a type for deduction.
    bool isContextualList(Expr const* input)
    {
      auto const* expr = input->IgnoreImplicit();
      auto const* ctor = dyn_cast<CXXConstructExpr>(expr);
      return isa<InitListExpr, CXXStdInitializerListExpr>(expr) ||
             (ctor != nullptr && ctor->isListInitialization() && !isa<CXXTemporaryObjectExpr>(ctor));
    }

    // An overload set or a function template supplies no type for deduction.
    bool isOverloadSet(Expr const* input)
    {
      auto const* expression = input->IgnoreUnlessSpelledInSource();

      while (auto const* unary = dyn_cast<UnaryOperator>(expression))
      {
        expression = unary->getSubExpr()->IgnoreUnlessSpelledInSource();
      }

      auto const* reference = dyn_cast<DeclRefExpr>(expression);
      auto const* function = reference != nullptr ? dyn_cast<FunctionDecl>(reference->getDecl()) : nullptr;
      return function != nullptr && (reference->hadMultipleCandidates() ||
                                     (function->isTemplateInstantiation() && !reference->hasExplicitTemplateArgs()));
    }

    bool hasOverloadSet(CXXConstructExpr const* construct)
    {
      return std::ranges::any_of(sourceArgs(construct),
                                 [](Expr const* argument)
                                 {
                                   auto const* list = initializerElements(argument);
                                   return list != nullptr ? llvm::any_of(list->inits(), isOverloadSet)
                                                          : isOverloadSet(argument);
                                 });
    }

    // Closure types have no name to spell.
    bool hasClosureArgument(ArrayRef<TemplateArgument> arguments)
    {
      return std::ranges::any_of(
        arguments,
        [](TemplateArgument const& argument)
        {
          if (argument.getKind() == TemplateArgument::Pack)
          {
            return hasClosureArgument(argument.pack_elements());
          }

          auto const* record =
            argument.getKind() == TemplateArgument::Type ? argument.getAsType()->getAsCXXRecordDecl() : nullptr;
          auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(record);
          return record != nullptr &&
                 (record->isLambda() ||
                  (specialization != nullptr && hasClosureArgument(specialization->getTemplateArgs().asArray())));
        });
    }

    bool isPairWithTypeChangingArgs(CXXConstructExpr const* construct)
    {
      auto const args = sourceArgs(construct);

      if (args.size() != 2)
      {
        return false;
      }

      for (std::uint32_t i = 0; i < args.size(); ++i)
      {
        QualType const targetType = getTemplateArgumentType(construct, i);

        if (auto const* sourceExpr = args[i]->IgnoreImplicit();
            targetType.isNull() || isContextualList(args[i]) || sourceExpr->getType().isNull() ||
            sourceExpr->getType().getCanonicalType().getUnqualifiedType() != targetType.getCanonicalType())
        {
          return true;
        }
      }

      return false;
    }

    bool isNonAliasTemplateSpecialization(TemplateSpecializationType const* tst)
    {
      if (tst == nullptr)
      {
        return false;
      }

      auto const* tmpl = tst->getTemplateName().getAsTemplateDecl();
      return tmpl != nullptr && !isa<TypeAliasTemplateDecl>(tmpl);
    }

    bool hasDirectTemplateArguments(TemplateSpecializationTypeLoc tsLoc, bool supportsAliasDeduction)
    {
      auto const* alias =
        dyn_cast_or_null<TypeAliasTemplateDecl>(tsLoc.getTypePtr()->getTemplateName().getAsTemplateDecl());

      if (alias == nullptr)
      {
        return true;
      }

      // Only a one-to-one alias lets us index the class arguments by their written positions.
      auto const* pattern = alias->getTemplatedDecl()->getUnderlyingType()->getAs<TemplateSpecializationType>();
      return supportsAliasDeduction && isNonAliasTemplateSpecialization(pattern) &&
             tsLoc.getNumArgs() == pattern->template_arguments().size() &&
             std::ranges::equal(pattern->template_arguments(),
                                alias->getInjectedTemplateArgs(alias->getASTContext()),
                                isSameTemplateArgument);
    }

    // Aliases share subtrees, so a type's size can be exponential in its spelling.
    // The canonical type also shows a non-deduced context, as in std::type_identity_t<T>.
    bool hasTemplateParameterReference(QualType type,
                                       TemplateTypeParmDecl const* parameter,
                                       llvm::SmallPtrSetImpl<Type const*>& visited)
    {
      type = type.getNonReferenceType().getCanonicalType();

      if (!type->isDependentType() || !visited.insert(type.getTypePtr()).second)
      {
        return false;
      }

      if (auto const* parameterType = dyn_cast<TemplateTypeParmType>(type); parameterType != nullptr)
      {
        return parameterType->getDepth() == parameter->getDepth() && parameterType->getIndex() == parameter->getIndex();
      }

      if (type->isPointerType() || type->isArrayType())
      {
        return hasTemplateParameterReference(QualType{type->getPointeeOrArrayElementType(), 0}, parameter, visited);
      }

      auto const* specialization = type->getAs<TemplateSpecializationType>();
      return specialization != nullptr &&
             std::ranges::any_of(specialization->template_arguments(),
                                 [parameter, &visited](TemplateArgument const& argument)
                                 {
                                   return argument.getKind() == TemplateArgument::Type &&
                                          hasTemplateParameterReference(argument.getAsType(), parameter, visited);
                                 });
    }

    bool hasTemplateParameterReference(QualType type, TemplateTypeParmDecl const* parameter)
    {
      auto visited = llvm::SmallPtrSet<Type const*, 8>{};
      return hasTemplateParameterReference(type, parameter, visited);
    }

    // This check models deduction of type parameters only.
    bool hasExplicitNonTypeArgument(ClassTemplateSpecializationDecl const* spec, std::uint32_t explicitTemplateArgCount)
    {
      if (spec == nullptr || explicitTemplateArgCount == 0)
      {
        return false;
      }

      auto const& args = spec->getTemplateArgs();

      for (std::uint32_t i = 0; i < explicitTemplateArgCount && i < args.size(); ++i)
      {
        if (auto const kind = args[i].getKind(); kind != TemplateArgument::Type && kind != TemplateArgument::Pack)
        {
          return true;
        }
      }

      return false;
    }

    bool isExplicitNonDefaultTemplateArgument(ClassTemplateSpecializationDecl const* spec,
                                              TemplateTypeParmDecl const* typeParm,
                                              std::uint32_t explicitTemplateArgCount)
    {
      auto const parameterIndex = typeParm->getIndex();

      if (parameterIndex >= explicitTemplateArgCount)
      {
        return false;
      }

      if (!typeParm->hasDefaultArgument())
      {
        return true;
      }

      auto const& args = spec->getTemplateArgs();

      if (args.size() <= parameterIndex)
      {
        return true;
      }

      // The default must match exactly, including cv-qualifiers.
      return !isSameTemplateArgument(args[parameterIndex], typeParm->getDefaultArgument().getArgument());
    }

    CXXConstructorDecl const* getPrimaryConstructorPattern(CXXConstructorDecl const* ctor)
    {
      auto const* pattern = ctor->getInstantiatedFromMemberFunction();

      if (pattern == nullptr)
      {
        pattern = ctor->getTemplateInstantiationPattern();
      }

      auto const* primary = dyn_cast_or_null<CXXConstructorDecl>(pattern);
      return primary != nullptr ? primary : ctor;
    }

    // Only tuple's element-wise guide is modeled. A forwarding constructor does not prove
    // how a custom guide maps its pack, so keep explicit packs even when such a guide would work.
    bool canDeduceTuplePack(CXXConstructExpr const* construct, ClassTemplateSpecializationDecl const* spec)
    {
      if (!spec->isInStdNamespace() || spec->getName() != "tuple")
      {
        return false;
      }

      auto const& arguments = spec->getTemplateArgs();

      if (arguments.size() != 1 || arguments[0].getKind() != TemplateArgument::Pack)
      {
        return false;
      }

      auto const elements = arguments[0].getPackAsArray();

      if (elements.size() != construct->getNumArgs())
      {
        return false;
      }

      for (std::uint32_t i = 0; i < elements.size(); ++i)
      {
        auto const* source = construct->getArg(i)->IgnoreImplicitAsWritten();

        if (isContextualList(construct->getArg(i)) || isa<CXXDefaultArgExpr>(source) || source->getType().isNull())
        {
          return false;
        }

        QualType const type = source->getType().getCanonicalType().getUnqualifiedType();

        if (elements[i].getKind() != TemplateArgument::Type || elements[i].getAsType().getCanonicalType() != type)
        {
          return false;
        }

        // An allocator tag or a single pair/tuple can select a different guide.
        if (auto const* record = type->getAsCXXRecordDecl();
            i == 0 && record != nullptr && record->isInStdNamespace() &&
            (record->getName() == "allocator_arg_t" ||
             (elements.size() == 1 && (record->getName() == "pair" || record->getName() == "tuple"))))
        {
          return false;
        }
      }

      return true;
    }

    bool hasTypeChangingConversion(Expr const* input, QualType parameterType, QualType targetType, ASTContext& context)
    {
      if ((input->getType()->isPointerType() || input->getType()->isMemberPointerType()) &&
          input->IgnoreImplicit()->isNullPointerConstant(context, Expr::NPC_ValueDependentIsNotNull) !=
            Expr::NPCK_NotNull)
      {
        return true;
      }

      // T deduces from the source argument, before conversions such as copying
      // a Derived into a Base. An explicit cast still fixes the type.
      auto sourceType = input->IgnoreUnlessSpelledInSource()->getType();

      if (sourceType.isNull() || targetType.isNull())
      {
        return true;
      }

      // By-value deduction drops top-level cv. T& and T* preserve qualifiers
      // on T, but in const T& or const T* the pattern supplies the const.
      if (!parameterType->isReferenceType())
      {
        sourceType = context.getAdjustedParameterType(sourceType).getUnqualifiedType();
      }

      auto const adjustedType = sourceType;
      auto pattern = parameterType.getNonReferenceType();

      while (pattern->isPointerType() && sourceType->isPointerType())
      {
        pattern = pattern->getPointeeType();
        sourceType = sourceType->getPointeeType();
      }

      if (!pattern->isTemplateTypeParmType())
      {
        // A conversion to T* or optional<T> cannot supply the missing deduction pattern.
        return !hasSameUnqualifiedCanonicalType(adjustedType, input->getType());
      }

      sourceType = sourceType.getCanonicalType();
      sourceType.removeLocalFastQualifiers(pattern.getCVRQualifiers());
      return !ASTContext::hasSameType(sourceType, targetType);
    }

    bool canOmitTypeParameter(CXXConstructExpr const* construct,
                              CXXConstructorDecl const* primaryCtor,
                              TemplateTypeParmDecl const* typeParm,
                              QualType targetType,
                              bool hasDefault)
    {
      bool canOmit = hasDefault;
      auto const count = std::min(construct->getNumArgs(), primaryCtor->getNumParams());

      for (std::uint32_t i = 0; i < count; ++i)
      {
        auto const* arg = construct->getArg(i);
        auto parameterType = primaryCtor->getParamDecl(i)->getType();
        auto const pattern = parameterType.getNonReferenceType();

        if (arg->isDefaultArgument() || !hasTemplateParameterReference(pattern, typeParm))
        {
          continue;
        }

        auto inputs = llvm::ArrayRef{&arg, 1U};

        if (auto const* inits = initializerElements(arg); inits != nullptr)
        {
          // A raw list cannot deduce T merely because T was instantiated as initializer_list.
          // Only an initializer_list parameter pattern deduces from its elements.
          auto const* specialization = pattern.getCanonicalType()->getAs<TemplateSpecializationType>();
          auto const* tmpl =
            specialization != nullptr ? specialization->getTemplateName().getAsTemplateDecl() : nullptr;

          if (tmpl == nullptr || !tmpl->isInStdNamespace() || tmpl->getName() != "initializer_list")
          {
            continue;
          }

          auto const elements = specialization->template_arguments();

          if (elements.size() != 1 || elements.front().getKind() != TemplateArgument::Type)
          {
            return false;
          }

          parameterType = elements.front().getAsType();
          inputs = inits->inits();
        }

        for (auto const* input : inputs)
        {
          // Another argument or the default can still supply the type.
          if (isContextualList(input))
          {
            continue;
          }

          if (hasTypeChangingConversion(input, parameterType, targetType, primaryCtor->getASTContext()))
          {
            return false;
          }

          canOmit = true;
        }
      }

      return canOmit;
    }

    // If the constructor doesn't constrain a parameter, CTAD can silently replace
    // an explicit argument with the default or a deduction guide's choice.
    bool hasExplicitNonDeducibleTemplateParameter(CXXConstructExpr const* construct,
                                                  std::uint32_t explicitTemplateArgCount)
    {
      if (construct == nullptr)
      {
        return false;
      }

      auto const* ctor = construct->getConstructor();

      if (ctor == nullptr)
      {
        return false;
      }

      auto const* spec = getTemplateSpecialization(construct->getType());

      if (spec == nullptr)
      {
        return false;
      }

      auto const* tmpl = spec->getSpecializedTemplate();

      if (tmpl == nullptr)
      {
        return false;
      }

      // Only the primary template supplies implicit deduction guides. A partial
      // specialization's constructor may accept entirely different arguments.
      if (isa<ClassTemplatePartialSpecializationDecl*>(spec->getSpecializedTemplateOrPartial()))
      {
        // atomic<T*> preserves the primary's by-value deduction from an exact pointer.
        auto const type = getTemplateArgumentType(construct, 0);
        return !tmpl->isInStdNamespace() || tmpl->getName() != "atomic" || type.isNull() || !type->isPointerType() ||
               sourceArgs(construct).size() != 1 || isContextualList(construct->getArg(0)) ||
               !hasSameUnqualifiedCanonicalType(construct->getArg(0)->IgnoreUnlessSpelledInSource()->getType(), type);
      }

      if (hasExplicitNonTypeArgument(spec, explicitTemplateArgCount))
      {
        return true;
      }

      // Walk up to the primary (un-instantiated) constructor declaration.
      // The instantiated constructor's parameter types are already substituted
      // (e.g. `int` instead of `T`), so we need the templated pattern.
      auto const* primaryCtor = getPrimaryConstructorPattern(ctor);

      return std::ranges::any_of(
        *tmpl->getTemplateParameters(),
        [&](NamedDecl const* namedDecl)
        {
          auto const* typeParm = dyn_cast<TemplateTypeParmDecl>(namedDecl);

          if (typeParm == nullptr)
          {
            return false;
          }

          if (typeParm->isParameterPack())
          {
            return typeParm->getIndex() < explicitTemplateArgCount && !canDeduceTuplePack(construct, spec);
          }

          auto const& args = spec->getTemplateArgs();
          auto const index = typeParm->getIndex();

          if (index >= args.size() || args[index].getKind() != TemplateArgument::Type)
          {
            return true;
          }

          bool const hasDefault = !isExplicitNonDefaultTemplateArgument(spec, typeParm, explicitTemplateArgCount);
          return !canOmitTypeParameter(construct, primaryCtor, typeParm, args[index].getAsType(), hasDefault);
        });
    }

    bool canDeduceSameArguments(CXXConstructExpr const* construct,
                                ClassTemplateSpecializationDecl const& specialization,
                                std::uint32_t explicitTemplateArgCount,
                                bool isDirect)
    {
      auto construction = Construction{
        .specialization = specialization,
        .constructor = *getPrimaryConstructorPattern(construct->getConstructor()),
        .expression = *construct,
        .arguments = sourceArgs(construct),
        .isDirect = isDirect,
      };

      if (hasExplicitNonDeducibleTemplateParameter(construct, explicitTemplateArgCount))
      {
        // A guide can deduce the arguments from the elements of an initializer list.
        construction.isConstructorDeducible = false;
        return construct->isStdInitListInitialization() &&
               !isa<ClassTemplatePartialSpecializationDecl*>(specialization.getSpecializedTemplateOrPartial()) &&
               !hasExplicitNonTypeArgument(&specialization, explicitTemplateArgCount) &&
               canDeduceSpecialization(construction);
      }

      // The model of tuple and of atomic<T*> above already covers their guides.
      return (specialization.isInStdNamespace() && specialization.getName() == "tuple") ||
             isa<ClassTemplatePartialSpecializationDecl*>(specialization.getSpecializedTemplateOrPartial()) ||
             canDeduceSpecialization(construction);
    }

    bool isUnsafeForCtad(CXXConstructExpr const* construct,
                         std::uint32_t explicitTemplateArgCount,
                         ArrayRef<StringRef> ignoredTemplates,
                         bool directInit)
    {
      if (construct == nullptr)
      {
        return true;
      }

      auto const templateName = getConstructedTemplateName(construct->getType());
      auto const* specialization = getTemplateSpecialization(construct->getType());

      // Only the primary template supplies implicit guides, without the constructors
      // it inherits before C++23. Deduction of a member template also involves the
      // enclosing specialization.
      if (specialization == nullptr || specialization->isExplicitSpecialization() ||
          specialization->getSpecializedTemplate()->getTemplateDepth() != 0 ||
          specialization->getSpecializedTemplate()->getInstantiatedFromMemberTemplate() != nullptr ||
          construct->getConstructor()->isInheritingConstructor())
      {
        return true;
      }

      // The deduced form would hide a primitive argument, which this check asks to spell.
      if (hasPrimitiveDeducedTemplateArgument(construct->getType()) || hasOverloadSet(construct))
      {
        return true;
      }

      // CTAD can make a previously inapplicable initializer_list constructor win:
      // std::vector{first, last} can store the iterators instead of copying the range.
      if (construct->isListInitialization() && !construct->isStdInitListInitialization() &&
          hasInitializerListConstructor(*construct->getConstructor()->getParent()))
      {
        return true;
      }

      // std::pair's two-argument guide deduces the element types even when its
      // forwarding constructor uses unrelated template parameters.
      return isAlwaysUnsafeTemplateName(templateName) ||
             hasAnyQualifiedName(*specialization->getSpecializedTemplate(), ignoredTemplates) ||
             isSizeOrCopyConstructor(construct, templateName, directInit) ||
             (templateName == "std::pair" && isPairWithTypeChangingArgs(construct)) ||
             (templateName != "std::pair" &&
              !canDeduceSameArguments(construct, *specialization, explicitTemplateArgCount, directInit));
    }

    // Every declarator of 'C<T> a{x}, b;' would need the same deduced type.
    bool hasOtherDeclaration(VarDecl const& variable, TemplateSpecializationTypeLoc tsLoc, SourceManager const& sm)
    {
      auto const& languageOptions = variable.getLangOpts();
      auto const next = [&](SourceLocation location)
      { return Lexer::findNextToken(location, sm, languageOptions, false); };
      auto optToken = next(tsLoc.getEndLoc());

      while (optToken && optToken->is(tok::raw_identifier) &&
             llvm::is_contained({"const", "volatile"}, optToken->getRawIdentifier()))
      {
        optToken = next(optToken->getLocation());
      }

      // A redeclaration can qualify the name.
      auto const name = variable.getQualifierLoc() ? variable.getQualifierLoc().getBeginLoc() : variable.getLocation();
      auto const optEnd = next(variable.getSourceRange().getEnd());
      return !optToken || optToken->getLocation() != name || (optEnd && optEnd->is(tok::comma));
    }

    AST_MATCHER(VarDecl, spellsTemplateArguments)
    {
      auto const* typeInfo = Node.getTypeSourceInfo();
      return typeInfo != nullptr && !getExplicitTemplateTypeLoc(typeInfo->getTypeLoc()).isNull();
    }

    // Diagnostic only: removing the argument list can change the deduced type, so
    // the author rewrites the arguments instead of accepting a mechanical edit.
    void reportCtadWarning(ClangTidyCheck& check, SourceLocation loc, TemplateSpecializationTypeLoc tsLoc)
    {
      check.diag(loc,
                 "consider using CTAD (Class Template Argument Deduction) instead of explicit template "
                 "arguments '%0<...>'")
        << getTemplateName(tsLoc);
    }

    void reportPrimitiveDeductionWarning(ClangTidyCheck& check, SourceLocation loc, QualType type, bool supportsToArray)
    {
      auto const deducedType = type.getCanonicalType().getUnqualifiedType();

      if (supportsToArray && getConstructedTemplateName(type) == "std::array")
      {
        check.diag(loc, "CTAD deduces primitive elements for %0; use std::to_array<T>({...}) so the size stays deduced")
          << deducedType;
        return;
      }

      check.diag(loc, "CTAD deduces primitive template arguments for %0; spell the template arguments explicitly")
        << deducedType;
    }

    bool isReportable(SourceLocation loc, SourceManager const& sm)
    {
      return loc.isValid() && !loc.isMacroID() && !sm.isInSystemHeader(loc);
    }
  } // namespace

  UseCtadCheck::UseCtadCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _ignoredTemplates{utils::options::parseStringList(Options.get("IgnoredTemplates", ""))}
  {
  }

  void UseCtadCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "IgnoredTemplates", utils::options::serializeStringList(_ignoredTemplates));
  }

  void UseCtadCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    auto const explicitTemplateTypeLoc = templateSpecializationTypeLoc();

    finder->addMatcher(cxxTemporaryObjectExpr(unless(isExpansionInSystemHeader()),
                                              hasTypeLoc(explicitTemplateTypeLoc),
                                              hasAnyArgument(unless(cxxDefaultArgExpr())),
                                              unless(isInTemplateInstantiation()))
                         .bind("temp_obj"),
                       this);

    // T(x) with one argument is a cast, and new keeps the type apart from the construction.
    finder->addMatcher(
      cxxFunctionalCastExpr(
        unless(isExpansionInSystemHeader()), hasTypeLoc(explicitTemplateTypeLoc), unless(isInTemplateInstantiation()))
        .bind("functional_cast"),
      this);
    finder->addMatcher(
      cxxNewExpr(unless(isExpansionInSystemHeader()), unless(isInTemplateInstantiation())).bind("new"), this);

    finder->addMatcher(varDecl(unless(isExpansionInSystemHeader()),
                               unless(isImplicit()),
                               unless(parmVarDecl()),
                               spellsTemplateArguments(),
                               unless(isInstantiated()))
                         .bind("var_decl"),
                       this);

    auto const primitiveDeduction = allOf(hasTypeLoc(loc(deducedTemplateSpecializationType())),
                                          hasType(hasPrimitiveDeduction()),
                                          unless(isExpansionInSystemHeader()));

    finder->addMatcher(
      cxxTemporaryObjectExpr(primitiveDeduction, unless(isInTemplateInstantiation())).bind("deduced_temp_obj"), this);
    finder->addMatcher(
      cxxFunctionalCastExpr(primitiveDeduction, unless(isInTemplateInstantiation())).bind("deduced_cast"), this);
    finder->addMatcher(
      varDecl(unless(isImplicit()), unless(parmVarDecl()), primitiveDeduction, unless(isInstantiated()))
        .bind("deduced_var"),
      this);
  }

  // Macro arguments such as CHECK(x == std::vector{1}) are written by the author, so the
  // primitive-deduction rule follows them to their spelling. Macro bodies stay exempt.
  void UseCtadCheck::checkDeduced(TypeSourceInfo const* typeInfo,
                                  QualType type,
                                  SourceLocation loc,
                                  Expr const* init,
                                  SourceManager const& sm)
  {
    while (loc.isMacroID() && sm.isMacroArgExpansion(loc))
    {
      loc = sm.getImmediateSpellingLoc(loc);
    }

    if (auto const* specialization = getTemplateSpecialization(type);
        typeInfo != nullptr && isDeducedTemplateTypeLoc(typeInfo->getTypeLoc()) && isReportable(loc, sm) &&
        (specialization == nullptr || !hasClosureArgument(specialization->getTemplateArgs().asArray())))
    {
      // Copy deduction passes an existing std::array, not elements for to_array.
      // Elided copies can appear as a transparent list around that array.
      auto const* list = init != nullptr ? dyn_cast<InitListExpr>(init->IgnoreImplicit()) : nullptr;
      reportPrimitiveDeductionWarning(
        *this, loc, type, getLangOpts().CPlusPlus20 && list != nullptr && !list->isTransparent());
    }
  }

  void UseCtadCheck::checkExplicit(TypeSourceInfo const* typeInfo,
                                   SourceLocation loc,
                                   Expr const* init,
                                   bool isDirectInit,
                                   DynTypedNode const& node,
                                   ASTContext& context)
  {
    auto const tsLoc = getExplicitTemplateTypeLoc(typeInfo->getTypeLoc());
    auto const* construct = init != nullptr ? dyn_cast<CXXConstructExpr>(init->IgnoreImplicit()) : nullptr;

    if (!isReportable(loc, context.getSourceManager()) || tsLoc.isNull() || construct == nullptr ||
        sourceArgs(construct).empty() || hasPrimitiveWrittenTemplateArgument(tsLoc) ||
        !hasDirectTemplateArguments(tsLoc, getLangOpts().CPlusPlus20))
    {
      return;
    }

    // An alias can be exempt on its own.
    if (auto const* written = tsLoc.getTypePtr()->getTemplateName().getAsTemplateDecl();
        (written != nullptr && hasAnyQualifiedName(*written, _ignoredTemplates)) ||
        isUnsafeForCtad(construct, tsLoc.getNumArgs(), _ignoredTemplates, isDirectInit) ||
        isCurrentSpecialization(tsLoc, enclosingContext(node, context)))
    {
      return;
    }

    reportCtadWarning(*this, loc, tsLoc);
  }

  void UseCtadCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto& context = *result.Context;

    if (auto const* deducedTempObj = result.Nodes.getNodeAs<CXXTemporaryObjectExpr>("deduced_temp_obj");
        deducedTempObj != nullptr)
    {
      checkDeduced(deducedTempObj->getTypeSourceInfo(),
                   deducedTempObj->getType(),
                   deducedTempObj->getBeginLoc(),
                   deducedTempObj,
                   sm);
    }
    else if (auto const* cast = result.Nodes.getNodeAs<CXXFunctionalCastExpr>("deduced_cast"); cast != nullptr)
    {
      checkDeduced(cast->getTypeInfoAsWritten(), cast->getType(), cast->getBeginLoc(), cast->getSubExpr(), sm);
    }
    else if (auto const* deducedVar = result.Nodes.getNodeAs<VarDecl>("deduced_var"); deducedVar != nullptr)
    {
      checkDeduced(
        deducedVar->getTypeSourceInfo(), deducedVar->getType(), deducedVar->getBeginLoc(), deducedVar->getInit(), sm);
    }
    else if (auto const* tempObj = result.Nodes.getNodeAs<CXXTemporaryObjectExpr>("temp_obj"); tempObj != nullptr)
    {
      checkExplicit(
        tempObj->getTypeSourceInfo(), tempObj->getBeginLoc(), tempObj, true, DynTypedNode::create(*tempObj), context);
    }
    else if (auto const* functionalCast = result.Nodes.getNodeAs<CXXFunctionalCastExpr>("functional_cast");
             functionalCast != nullptr)
    {
      checkExplicit(functionalCast->getTypeInfoAsWritten(),
                    functionalCast->getBeginLoc(),
                    functionalCast->getSubExpr(),
                    true,
                    DynTypedNode::create(*functionalCast),
                    context);
    }
    else if (auto const* allocation = result.Nodes.getNodeAs<CXXNewExpr>("new");
             allocation != nullptr && !allocation->isArray())
    {
      auto const* typeInfo = allocation->getAllocatedTypeSourceInfo();
      auto const loc = typeInfo->getTypeLoc().getBeginLoc();
      checkExplicit(typeInfo, loc, allocation->getInitializer(), true, DynTypedNode::create(*allocation), context);

      if (hasPrimitiveDeducedTemplateArgument(allocation->getAllocatedType()))
      {
        checkDeduced(typeInfo, allocation->getAllocatedType(), loc, allocation->getInitializer(), sm);
      }
    }
    else if (auto const* varDecl = result.Nodes.getNodeAs<VarDecl>("var_decl"); varDecl != nullptr)
    {
      // Other redeclarations have no initializer to deduce from.
      if (auto const* init = varDecl->getInit();
          init != nullptr &&
          !hasOtherDeclaration(*varDecl, getExplicitTemplateTypeLoc(varDecl->getTypeSourceInfo()->getTypeLoc()), sm))
      {
        checkExplicit(varDecl->getTypeSourceInfo(),
                      varDecl->getBeginLoc(),
                      init,
                      varDecl->isDirectInit(),
                      DynTypedNode::create(*varDecl),
                      context);
      }
    }
  }
} // namespace clang::tidy::aobus
