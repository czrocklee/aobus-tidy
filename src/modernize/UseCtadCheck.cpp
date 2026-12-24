// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseCtadCheck.h"

#include "InitializationHelpers.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/ArrayRef.h>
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

    std::uint32_t countSourceArgs(CXXConstructExpr const* construct)
    {
      if (construct == nullptr)
      {
        return 0;
      }

      std::uint32_t count = 0;

      for (auto const* argument : construct->arguments())
      {
        if (argument != nullptr && !isa<CXXDefaultArgExpr>(argument))
        {
          ++count;
        }
      }

      return count;
    }

    Expr const* getSourceArgument(CXXConstructExpr const* construct, std::uint32_t index)
    {
      if (construct == nullptr)
      {
        return nullptr;
      }

      std::uint32_t sourceIndex = 0;

      for (auto const* argument : construct->arguments())
      {
        if (argument == nullptr || isa<CXXDefaultArgExpr>(argument))
        {
          continue;
        }

        if (sourceIndex == index)
        {
          return argument;
        }

        ++sourceIndex;
      }

      return nullptr;
    }

    InitListExpr const* findInitListExpr(Expr const* expr)
    {
      if (expr == nullptr)
      {
        return nullptr;
      }

      if (auto const* initList = dyn_cast<InitListExpr>(expr); initList != nullptr)
      {
        return initList;
      }

      for (auto const* child : expr->children())
      {
        if (auto const* childExpr = dyn_cast_or_null<Expr>(child); childExpr != nullptr)
        {
          if (auto const* initList = findInitListExpr(childExpr); initList != nullptr)
          {
            return initList;
          }
        }
      }

      return nullptr;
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

    bool isTypeChangingInitializerElement(Expr const* init, QualType valueType)
    {
      if (init == nullptr)
      {
        return true;
      }

      auto const* expr = init->IgnoreImplicit();

      if (expr == nullptr || !hasSameUnqualifiedCanonicalType(expr->getType(), valueType))
      {
        return true;
      }

      if (isa<InitListExpr>(expr))
      {
        return true;
      }

      auto const* construct = dyn_cast<CXXConstructExpr>(expr);

      if (construct == nullptr || isa<CXXTemporaryObjectExpr>(construct))
      {
        return false;
      }

      if (countSourceArgs(construct) != 1)
      {
        return true;
      }

      auto const* sourceArgument = getSourceArgument(construct, 0);

      if (sourceArgument == nullptr)
      {
        return true;
      }

      auto const* sourceExpr = sourceArgument->IgnoreImplicit();

      return sourceExpr == nullptr || !hasSameUnqualifiedCanonicalType(sourceExpr->getType(), valueType);
    }

    bool isInitializerListWithTypeChangingElements(CXXConstructExpr const* construct, StringRef templateName)
    {
      if (!construct->isStdInitListInitialization())
      {
        return false;
      }

      if (templateName != "std::vector" && templateName != "std::set" && templateName != "std::multiset" &&
          templateName != "std::flat_set")
      {
        return false;
      }

      QualType const valueType = getTemplateArgumentType(construct, 0);
      auto const* sourceArgument = getSourceArgument(construct, 0);
      auto const* initList = findInitListExpr(sourceArgument);

      if (valueType.isNull() || initList == nullptr)
      {
        return true;
      }

      return std::ranges::any_of(
        initList->inits(), [valueType](auto const* init) { return isTypeChangingInitializerElement(init, valueType); });
    }

    bool isSizeOrCopyConstructor(CXXConstructExpr const* construct, StringRef templateName)
    {
      auto const count = countSourceArgs(construct);

      if (count != 1 && count != 2)
      {
        return false;
      }

      auto const firstType = getSourceArgument(construct, 0)->IgnoreImplicit()->getType();

      if (count == 1 && hasSameUnqualifiedCanonicalType(firstType, construct->getType()))
      {
        return true;
      }

      if (isSequenceTemplateName(templateName) && firstType->isIntegerType())
      {
        return count == 1 ? !construct->isStdInitListInitialization() : !construct->isListInitialization();
      }

      return count == 2 && (firstType->isPointerType() || firstType->isNullPtrType()) &&
             getSourceArgument(construct, 1)->IgnoreImplicit()->getType()->isIntegerType();
    }

    bool isPairWithTypeChangingArgs(CXXConstructExpr const* construct)
    {
      auto const sourceArgCount = countSourceArgs(construct);

      if (sourceArgCount != 2)
      {
        return false;
      }

      for (std::uint32_t i = 0; i < sourceArgCount; ++i)
      {
        QualType const targetType = getTemplateArgumentType(construct, i);
        auto const* sourceArgument = getSourceArgument(construct, i);

        if (targetType.isNull() || sourceArgument == nullptr)
        {
          return true;
        }

        if (auto const* sourceExpr = sourceArgument->IgnoreImplicit();
            sourceExpr == nullptr || isa<InitListExpr>(sourceExpr) ||
            !hasSameUnqualifiedCanonicalType(sourceExpr->getType(), targetType))
        {
          return true;
        }
      }

      return false;
    }

    constexpr std::int32_t kMaxTypeReferencesDepth = 64;

    bool hasTemplateParameterReference(QualType type, TemplateTypeParmDecl const* parameter, std::int32_t depth = 0);

    bool hasTemplateParameterReference(ArrayRef<TemplateArgument> arguments,
                                       TemplateTypeParmDecl const* parameter,
                                       std::int32_t depth)
    {
      return std::ranges::any_of(arguments,
                                 [parameter, depth](TemplateArgument const& argument)
                                 {
                                   return argument.getKind() == TemplateArgument::Type &&
                                          hasTemplateParameterReference(argument.getAsType(), parameter, depth + 1);
                                 });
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

    bool hasTemplateParameterReference(QualType type, TemplateTypeParmDecl const* parameter, std::int32_t depth)
    {
      if (type.isNull() || parameter == nullptr || depth > kMaxTypeReferencesDepth)
      {
        return false;
      }

      type = type.getNonReferenceType().getUnqualifiedType();

      if (auto const* parmType = type->getAs<TemplateTypeParmType>(); parmType != nullptr)
      {
        return parmType->getDepth() == parameter->getDepth() && parmType->getIndex() == parameter->getIndex();
      }

      if (auto const* substParmType = type->getAs<SubstTemplateTypeParmType>(); substParmType != nullptr)
      {
        auto const* replaced = substParmType->getReplacedParameter();

        if (replaced == nullptr)
        {
          return false;
        }

        return (replaced->getDepth() == parameter->getDepth() && replaced->getIndex() == parameter->getIndex()) ||
               hasTemplateParameterReference(substParmType->getReplacementType(), parameter, depth + 1);
      }

      if (type->isPointerType() || type->isArrayType())
      {
        return hasTemplateParameterReference(
          type->getPointeeOrArrayElementType()->getCanonicalTypeInternal(), parameter, depth + 1);
      }

      // An alias can hide a non-deduced context, as in std::type_identity_t<T>.
      // Inspect the underlying type rather than counting the alias's written arguments.
      if (auto const* tst = type->getAs<TemplateSpecializationType>();
          isNonAliasTemplateSpecialization(tst) &&
          hasTemplateParameterReference(tst->template_arguments(), parameter, depth))
      {
        return true;
      }

      if (auto const* spec = getTemplateSpecialization(type);
          spec != nullptr && hasTemplateParameterReference(spec->getTemplateArgs().asArray(), parameter, depth))
      {
        return true;
      }

      auto const desugared = type->getLocallyUnqualifiedSingleStepDesugaredType();

      return desugared != type && hasTemplateParameterReference(desugared, parameter, depth + 1);
    }

    bool isSameTemplateArgument(TemplateArgument const& lhs, TemplateArgument const& rhs)
    {
      // The default must match exactly, including cv-qualifiers.
      return lhs.getKind() == TemplateArgument::Type && rhs.getKind() == TemplateArgument::Type &&
             lhs.getAsType().getCanonicalType() == rhs.getAsType().getCanonicalType();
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

        if (isa<InitListExpr, CXXDefaultArgExpr>(source) || source->getType().isNull())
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

    bool hasTypeChangingConversion(Expr const* input, QualType parameterType, ASTContext& context)
    {
      if ((input->getType()->isPointerType() || input->getType()->isMemberPointerType()) &&
          input->IgnoreImplicit()->isNullPointerConstant(context, Expr::NPC_ValueDependentIsNotNull) !=
            Expr::NPCK_NotNull)
      {
        return true;
      }

      // T deduces from the source argument, before conversions such as copying
      // a Derived into a Base. An explicit cast still fixes the type.
      if (!parameterType.getNonReferenceType()->isTemplateTypeParmType())
      {
        return false;
      }

      auto sourceType = input->IgnoreUnlessSpelledInSource()->getType();

      if (sourceType.isNull())
      {
        return true;
      }

      if (!parameterType->isReferenceType())
      {
        sourceType = context.getAdjustedParameterType(sourceType);
      }

      return !hasSameUnqualifiedCanonicalType(sourceType, input->getType());
    }

    bool canOmitTypeParameter(CXXConstructExpr const* construct,
                              CXXConstructorDecl const* primaryCtor,
                              TemplateTypeParmDecl const* typeParm,
                              bool hasDefault)
    {
      bool canOmit = hasDefault;
      auto const count = std::min(construct->getNumArgs(), primaryCtor->getNumParams());

      for (std::uint32_t i = 0; i < count; ++i)
      {
        auto const* arg = construct->getArg(i);
        auto const parameterType = primaryCtor->getParamDecl(i)->getType();
        auto const pattern = parameterType.getNonReferenceType();

        if (arg->isDefaultArgument() || !hasTemplateParameterReference(pattern, typeParm))
        {
          continue;
        }

        auto inputs = llvm::ArrayRef{&arg, 1U};

        if (auto const* list = dyn_cast<CXXStdInitializerListExpr>(arg->IgnoreImplicit()); list != nullptr)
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

          auto const* inits = dyn_cast<InitListExpr>(list->getSubExpr()->IgnoreImplicit());

          if (inits == nullptr)
          {
            return false;
          }

          inputs = inits->inits();
        }

        for (auto const* input : inputs)
        {
          // A braced scalar gets its type from the parameter. Another argument or the
          // default can still supply the type; a bare nullptr instead conflicts with it.
          if (input->getType()->isScalarType() && isa<InitListExpr>(input->IgnoreImplicit()))
          {
            continue;
          }

          if (hasTypeChangingConversion(input, parameterType, primaryCtor->getASTContext()))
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

      auto const* parameterList = tmpl->getTemplateParameters();

      if (parameterList == nullptr)
      {
        return false;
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
        *parameterList,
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

          bool const hasDefault = !isExplicitNonDefaultTemplateArgument(spec, typeParm, explicitTemplateArgCount);
          return !canOmitTypeParameter(construct, primaryCtor, typeParm, hasDefault);
        });
    }

    bool isUnsafeForCtad(CXXConstructExpr const* construct,
                         std::uint32_t explicitTemplateArgCount,
                         ArrayRef<StringRef> ignoredTemplates)
    {
      if (construct == nullptr)
      {
        return true;
      }

      auto const templateName = getConstructedTemplateName(construct->getType());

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
             std::ranges::any_of(ignoredTemplates,
                                 [&](StringRef name)
                                 {
                                   name.consume_front("::");
                                   return name == templateName;
                                 }) ||
             (templateName != "std::pair" &&
              hasExplicitNonDeducibleTemplateParameter(construct, explicitTemplateArgCount)) ||
             isSizeOrCopyConstructor(construct, templateName) ||
             (templateName == "std::pair" && isPairWithTypeChangingArgs(construct)) ||
             isInitializerListWithTypeChangingElements(construct, templateName);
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

    // std::array points at std::to_array directly: spelling std::array<T, N> would only
    // trade this finding for aobus-modernize-use-std-to-array.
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
                                              hasAnyArgument(unless(cxxDefaultArgExpr())))
                         .bind("temp_obj"),
                       this);

    finder->addMatcher(
      varDecl(unless(isExpansionInSystemHeader()),
              unless(isImplicit()),
              unless(parmVarDecl()),
              hasTypeLoc(explicitTemplateTypeLoc),
              hasInitializer(cxxConstructExpr(hasAnyArgument(unless(cxxDefaultArgExpr()))).bind("var_init")))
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

  void UseCtadCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const isReportable = [&sm](SourceLocation loc)
    { return loc.isValid() && !loc.isMacroID() && !sm.isInSystemHeader(loc); };

    // Macro arguments such as CHECK(x == std::vector{1}) are written by the author, so the
    // primitive-deduction rule follows them to their spelling. Macro bodies stay exempt.
    auto const checkDeduced = [&](TypeSourceInfo const* typeInfo, QualType type, SourceLocation loc)
    {
      while (loc.isMacroID() && sm.isMacroArgExpansion(loc))
      {
        loc = sm.getImmediateSpellingLoc(loc);
      }

      if (typeInfo != nullptr && isDeducedTemplateTypeLoc(typeInfo->getTypeLoc()) && isReportable(loc))
      {
        reportPrimitiveDeductionWarning(*this, loc, type, getLangOpts().CPlusPlus20);
      }
    };

    if (auto const* deducedTempObj = result.Nodes.getNodeAs<CXXTemporaryObjectExpr>("deduced_temp_obj");
        deducedTempObj != nullptr)
    {
      checkDeduced(deducedTempObj->getTypeSourceInfo(), deducedTempObj->getType(), deducedTempObj->getBeginLoc());
    }
    else if (auto const* cast = result.Nodes.getNodeAs<CXXFunctionalCastExpr>("deduced_cast"); cast != nullptr)
    {
      checkDeduced(cast->getTypeInfoAsWritten(), cast->getType(), cast->getBeginLoc());
    }
    else if (auto const* deducedVar = result.Nodes.getNodeAs<VarDecl>("deduced_var"); deducedVar != nullptr)
    {
      checkDeduced(deducedVar->getTypeSourceInfo(), deducedVar->getType(), deducedVar->getBeginLoc());
    }
    else if (auto const* tempObj = result.Nodes.getNodeAs<CXXTemporaryObjectExpr>("temp_obj"); tempObj != nullptr)
    {
      auto const loc = tempObj->getBeginLoc();
      auto const tsLoc = getExplicitTemplateTypeLoc(tempObj->getTypeSourceInfo()->getTypeLoc());

      if (isReportable(loc) && !tsLoc.isNull() && !hasPrimitiveWrittenTemplateArgument(tsLoc) &&
          !isUnsafeForCtad(tempObj, tsLoc.getNumArgs(), _ignoredTemplates))
      {
        reportCtadWarning(*this, loc, tsLoc);
      }
    }
    else if (auto const* varDecl = result.Nodes.getNodeAs<VarDecl>("var_decl"); varDecl != nullptr)
    {
      auto const* init = result.Nodes.getNodeAs<CXXConstructExpr>("var_init");
      auto const loc = varDecl->getBeginLoc();
      auto const tsLoc = getExplicitTemplateTypeLoc(varDecl->getTypeSourceInfo()->getTypeLoc());

      if (init != nullptr && isReportable(loc) && !tsLoc.isNull() && !hasPrimitiveWrittenTemplateArgument(tsLoc) &&
          !isUnsafeForCtad(init, tsLoc.getNumArgs(), _ignoredTemplates))
      {
        reportCtadWarning(*this, loc, tsLoc);
      }
    }
  }
} // namespace clang::tidy::aobus
