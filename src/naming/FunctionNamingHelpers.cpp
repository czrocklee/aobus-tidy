// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "FunctionNamingHelpers.h"

#include "support/QualifiedNames.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Attr.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Type.h>
#include <clang/Basic/IdentifierTable.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/Specifiers.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>

#include <algorithm>

namespace clang::tidy::aobus::function_naming
{
  namespace
  {
    bool hasForeignOverride(CXXMethodDecl const& method, SourceManager const& sourceManager)
    {
      return std::ranges::any_of(
        method.overridden_methods(),
        [&sourceManager](CXXMethodDecl const* overridden)
        {
          SourceLocation const location = sourceManager.getExpansionLoc(overridden->getLocation());
          return sourceManager.isInSystemHeader(location) || hasForeignOverride(*overridden, sourceManager);
        });
    }

    ClassTemplateSpecializationDecl const* specializationOf(CXXRecordDecl const& record,
                                                            StringRef qualifiedTemplateName)
    {
      auto const* definition = record.getDefinition();
      auto const* specialization =
        dyn_cast<ClassTemplateSpecializationDecl>(definition != nullptr ? definition : &record);
      auto const* classTemplate = specialization != nullptr ? specialization->getSpecializedTemplate() : nullptr;
      return classTemplate != nullptr && classTemplate->getQualifiedNameAsString() == qualifiedTemplateName
               ? specialization
               : nullptr;
    }

    CXXRecordDecl const* findRecursiveAstVisitorBase(CXXRecordDecl const& record)
    {
      if (!record.hasDefinition())
      {
        return nullptr;
      }

      for (CXXBaseSpecifier const& base : record.bases())
      {
        // A dependent CRTP base has template identity but no record declaration yet.
        if (auto const* specialization = base.getType()->getAs<TemplateSpecializationType>(); specialization != nullptr)
        {
          auto const* classTemplate =
            dyn_cast_or_null<ClassTemplateDecl>(specialization->getTemplateName().getAsTemplateDecl());

          if (classTemplate != nullptr && classTemplate->getQualifiedNameAsString() == "clang::RecursiveASTVisitor")
          {
            return classTemplate->getTemplatedDecl()->getDefinition();
          }
        }

        CXXRecordDecl const* baseRecord = base.getType()->getAsCXXRecordDecl();

        if (baseRecord == nullptr)
        {
          continue;
        }

        if (auto const* specialization = specializationOf(*baseRecord, "clang::RecursiveASTVisitor");
            specialization != nullptr)
        {
          return specialization->getSpecializedTemplate()->getTemplatedDecl()->getDefinition();
        }

        if (CXXRecordDecl const* nestedBase = findRecursiveAstVisitorBase(*baseRecord); nestedBase != nullptr)
        {
          return nestedBase;
        }
      }

      return nullptr;
    }

    bool hasRavCustomizationName(StringRef name)
    {
      return (name.starts_with("Visit") && name.size() > StringRef{"Visit"}.size()) ||
             (name.starts_with("Traverse") && name.size() > StringRef{"Traverse"}.size()) ||
             (name.starts_with("WalkUpFrom") && name.size() > StringRef{"WalkUpFrom"}.size()) ||
             name == "dataTraverseStmtPre" || name == "dataTraverseStmtPost";
    }

    bool hasCompatibleParameters(CXXMethodDecl const& method, CXXMethodDecl const& frameworkMethod)
    {
      if (method.param_size() > frameworkMethod.param_size() || method.isConst() != frameworkMethod.isConst() ||
          method.getRefQualifier() != frameworkMethod.getRefQualifier())
      {
        return false;
      }

      auto const* methodParameter = method.param_begin();
      auto const* frameworkParameter = frameworkMethod.param_begin();

      for (; methodParameter != method.param_end(); ++methodParameter, ++frameworkParameter)
      {
        if ((*methodParameter)->getType().getCanonicalType() != (*frameworkParameter)->getType().getCanonicalType())
        {
          return false;
        }
      }

      for (; frameworkParameter != frameworkMethod.param_end(); ++frameworkParameter)
      {
        if (!(*frameworkParameter)->hasDefaultArg())
        {
          return false;
        }
      }

      return true;
    }

    bool isRecursiveAstVisitorCustomization(CXXMethodDecl const& method)
    {
      if (!hasRavCustomizationName(method.getName()) || !method.getReturnType()->isBooleanType())
      {
        return false;
      }

      auto const* parent = method.getParent();
      CXXRecordDecl const* ravBase = parent == nullptr ? nullptr : findRecursiveAstVisitorBase(*parent);

      if (ravBase == nullptr)
      {
        return false;
      }

      DeclContext::lookup_result const candidates = ravBase->lookup(method.getDeclName());
      return std::ranges::any_of(candidates,
                                 [&method](NamedDecl const* declaration)
                                 {
                                   auto const* frameworkMethod = dyn_cast<CXXMethodDecl>(declaration);
                                   return frameworkMethod != nullptr &&
                                          frameworkMethod->getReturnType()->isBooleanType() &&
                                          hasCompatibleParameters(method, *frameworkMethod);
                                 });
    }

    struct Specialization final
    {
      TemplateDecl const* declaration = nullptr;
      ArrayRef<TemplateArgument> arguments;
    };

    // A dependent specialization has a template and arguments, but no record.
    Specialization specializationOf(QualType type)
    {
      type = type.getCanonicalType().getUnqualifiedType();

      if (auto const* dependent = type->getAs<TemplateSpecializationType>(); dependent != nullptr)
      {
        return {
          .declaration = dependent->getTemplateName().getAsTemplateDecl(),
          .arguments = dependent->template_arguments(),
        };
      }

      auto const* record = dyn_cast_or_null<ClassTemplateSpecializationDecl>(type->getAsCXXRecordDecl());
      return record != nullptr ? Specialization{.declaration = record->getSpecializedTemplate(),
                                                .arguments = record->getTemplateArgs().asArray(),}
                               : Specialization{};
    }

    bool isNamed(Specialization const& specialization, ArrayRef<StringRef> qualifiedNames)
    {
      return specialization.declaration != nullptr &&
             llvm::is_contained(qualifiedNames, specialization.declaration->getQualifiedNameAsString());
    }

    bool hasWinrtInterfaceInTemplateArgument(TemplateArgument const& argument,
                                             ArrayRef<StringRef> interfaces,
                                             QualType elementType)
    {
      if (argument.getKind() == TemplateArgument::Type)
      {
        auto const interface = specializationOf(argument.getAsType());
        return isNamed(interface, interfaces) &&
               (elementType.isNull() ||
                (!interface.arguments.empty() && interface.arguments.front().getKind() == TemplateArgument::Type &&
                 interface.arguments.front().getAsType().getCanonicalType().getUnqualifiedType() == elementType));
      }

      return argument.getKind() == TemplateArgument::Pack &&
             llvm::any_of(argument.pack_elements(),
                          [&](TemplateArgument const& element)
                          { return hasWinrtInterfaceInTemplateArgument(element, interfaces, elementType); });
    }

    bool hasWinrtInterface(CXXRecordDecl const& record, ArrayRef<StringRef> interfaces, QualType elementType = {})
    {
      return record.hasDefinition() &&
             llvm::any_of(
               record.bases(),
               [&](CXXBaseSpecifier const& base)
               {
                 if (auto const specialization = specializationOf(base.getType());
                     isNamed(specialization, {"winrt::implements"}) && !specialization.arguments.empty() &&
                     llvm::any_of(specialization.arguments.drop_front(),
                                  [&](TemplateArgument const& argument)
                                  { return hasWinrtInterfaceInTemplateArgument(argument, interfaces, elementType); }))
                 {
                   return true;
                 }

                 auto const* baseRecord = base.getType()->getAsCXXRecordDecl();
                 return baseRecord != nullptr && hasWinrtInterface(*baseRecord, interfaces, elementType);
               });
    }

    // Projection inputs accept the interface element by value or const lvalue reference.
    bool isWinrtInput(QualType type)
    {
      return !type->isRValueReferenceType() && !type.getNonReferenceType().isVolatileQualified() &&
             (!type->isLValueReferenceType() || type.getNonReferenceType().isConstQualified());
    }

    bool isUint32Reference(QualType type, ASTContext const& context)
    {
      auto const* reference = type->getAs<LValueReferenceType>();

      if (reference == nullptr)
      {
        return false;
      }

      QualType const valueType = reference->getPointeeType();
      return !valueType.isConstQualified() && valueType->isUnsignedIntegerType() &&
             context.getTypeSize(valueType) == 32;
    }

    bool isWinrtStandardInterfaceMethod(CXXMethodDecl const& method)
    {
      if (!method.getReturnType()->isBooleanType())
      {
        return false;
      }

      auto const* parent = method.getParent();

      if (parent == nullptr)
      {
        return false;
      }

      StringRef const name = method.getName();

      if ((name == "HasCurrent" || name == "MoveNext") && method.param_empty())
      {
        return hasWinrtInterface(*parent, {"winrt::Windows::Foundation::Collections::IIterator"});
      }

      if (method.param_empty() || method.isStatic() || method.isVolatile() || method.getRefQualifier() != RQ_None ||
          !isWinrtInput(method.getParamDecl(0)->getType()))
      {
        return false;
      }

      QualType const elementType =
        method.getParamDecl(0)->getType().getNonReferenceType().getCanonicalType().getUnqualifiedType();

      if (name == "IndexOf")
      {
        return method.param_size() == 2 &&
               isUint32Reference(method.getParamDecl(1)->getType(), method.getASTContext()) &&
               hasWinrtInterface(*parent,
                                 {
                                   "winrt::Windows::Foundation::Collections::IVector",
                                   "winrt::Windows::Foundation::Collections::IVectorView",
                                 },
                                 elementType);
      }

      if (name == "Insert")
      {
        return method.param_size() == 2 && isWinrtInput(method.getParamDecl(1)->getType()) &&
               hasWinrtInterface(*parent, {"winrt::Windows::Foundation::Collections::IMap"}, elementType);
      }

      return name == "HasKey" && method.param_size() == 1 &&
             hasWinrtInterface(
               *parent,
               {"winrt::Windows::Foundation::Collections::IMap", "winrt::Windows::Foundation::Collections::IMapView"},
               elementType);
    }

    // Whether the type is a coroutine handle or can stand for one in a template.
    bool isCoroutineHandle(QualType type)
    {
      type = type.getNonReferenceType();

      if (auto const* expansion = type->getAs<PackExpansionType>(); expansion != nullptr)
      {
        type = expansion->getPattern().getNonReferenceType();
      }

      return type->isTemplateTypeParmType() || !matchedTypeName(type, {"std::coroutine_handle"}).empty();
    }

    // Whether the class has a constructor for a coroutine handle.
    bool canHoldCoroutineHandle(CXXRecordDecl const& record)
    {
      return record.hasDefinition() &&
             llvm::any_of(record.getDefinition()->decls(),
                          [](Decl const* member)
                          {
                            auto const* function = member->getAsFunction();
                            auto const* constructor = dyn_cast_or_null<CXXConstructorDecl>(function);
                            return constructor != nullptr && constructor->getNumParams() != 0 &&
                                   constructor->getMinRequiredArguments() <= 1 &&
                                   isCoroutineHandle(constructor->getParamDecl(0)->getType());
                          });
    }

    // Whether a coroutine handle can reach the first parameter. The type can be a template parameter or a pack.
    bool canAcceptCoroutineHandle(CXXMethodDecl const& method)
    {
      if (method.getNumNonObjectParams() == 0)
      {
        return method.isVariadic();
      }

      auto const type = method.getNonObjectParameter(0)->getType();
      auto const* record = type.getNonReferenceType()->getAsCXXRecordDecl();
      return isCoroutineHandle(type) || (record != nullptr && canHoldCoroutineHandle(*record));
    }

    // The compiler looks for these names in a promise type or an awaiter.
    bool isCoroutineCallback(CXXMethodDecl const& declaration)
    {
      if (!declaration.getASTContext().getLangOpts().CPlusPlus20)
      {
        return false;
      }

      // An out-of-line definition can add default arguments.
      auto const& method = *cast<CXXMethodDecl>(declaration.getMostRecentDecl());
      auto const required = method.getMinRequiredExplicitArguments();
      bool const canTakeOne = required <= 1 && (method.getNumNonObjectParams() > 0 || method.isVariadic());
      auto const isOneOf = [name = method.getName()](ArrayRef<StringRef> names)
      { return llvm::is_contained(names, name); };
      return (required == 0 && isOneOf({
                                 "get_return_object",
                                 "get_return_object_on_allocation_failure",
                                 "initial_suspend",
                                 "final_suspend",
                                 "return_void",
                                 "unhandled_exception",
                                 "await_ready",
                                 "await_resume",
                               })) ||
             (canTakeOne && isOneOf({"return_value", "yield_value", "await_transform"})) ||
             (canTakeOne && method.getName() == "await_suspend" && canAcceptCoroutineHandle(method));
    }

    // A range-based for loop and std::ranges find the iterators by name.
    bool isRangeAccess(FunctionDecl const& function)
    {
      auto const* method = dyn_cast<CXXMethodDecl>(&function);
      auto const count = method != nullptr ? method->getNumNonObjectParams() : function.param_size();
      return function.getReturnType()->isPointerType() &&
             count == (method != nullptr && !method->isStatic() ? 0U : 1U) &&
             llvm::is_contained(
               {"begin", "end", "rbegin", "rend", "cbegin", "cend", "crbegin", "crend", "data"}, function.getName());
    }

    // A structured binding calls get<0>().
    bool isTupleAccess(FunctionDecl const& function)
    {
      auto const* pattern = function.getPrimaryTemplate();
      pattern = pattern != nullptr ? pattern : function.getDescribedFunctionTemplate();
      auto const required = isa<CXXMethodDecl>(function) ? 0U : 1U;
      return pattern != nullptr && function.getName() == "get" && !pattern->getTemplateParameters()->empty() &&
             isa<NonTypeTemplateParmDecl>(pattern->getTemplateParameters()->getParam(0)) &&
             function.getMinRequiredExplicitArguments() == required;
    }

    bool hasCharacterType(CXXRecordDecl const& record)
    {
      return !record.lookup(&record.getASTContext().Idents.get("char_type")).empty() ||
             (record.hasDefinition() && llvm::any_of(record.bases(),
                                                     [](CXXBaseSpecifier const& base)
                                                     {
                                                       auto const* baseRecord = base.getType()->getAsCXXRecordDecl();
                                                       return isNamed(specializationOf(base.getType()),
                                                                      {"std::char_traits"}) ||
                                                              (baseRecord != nullptr && hasCharacterType(*baseRecord));
                                                     }));
    }

    // std::basic_string and the streams call these members of their traits.
    bool isCharacterTraitsMethod(CXXMethodDecl const& method)
    {
      auto const name = method.getName();
      return (name == "eq" || name == "lt" || name == "eq_int_type") && method.isStatic() && method.param_size() == 2 &&
             hasCharacterType(*method.getParent());
    }

    ClassTemplateDecl const* templateOf(CXXRecordDecl const& record)
    {
      auto const* partial = dyn_cast<ClassTemplatePartialSpecializationDecl>(&record);
      return partial != nullptr ? partial->getSpecializedTemplate() : record.getDescribedClassTemplate();
    }

    // Whether a base class can declare a foreign virtual function of that name. The template arguments of the base
    // are not known yet, and it can be a template parameter itself.
    bool canInheritForeign(CXXRecordDecl const& record, DeclarationName name, SourceManager const& sourceManager)
    {
      auto const isForeignVirtual = [&](NamedDecl const* member)
      {
        auto const* method = dyn_cast<CXXMethodDecl>(member);
        return method != nullptr && method->isVirtual() && sourceManager.isInSystemHeader(method->getLocation());
      };
      return llvm::any_of(
        record.bases(),
        [&](CXXBaseSpecifier const& base)
        {
          auto const* classTemplate = dyn_cast_or_null<ClassTemplateDecl>(specializationOf(base.getType()).declaration);
          auto const* known =
            classTemplate != nullptr ? classTemplate->getTemplatedDecl() : base.getType()->getAsCXXRecordDecl();

          if (known == nullptr || !known->hasDefinition())
          {
            return known == nullptr || sourceManager.isInSystemHeader(known->getLocation());
          }

          known = known->getDefinition();
          return llvm::any_of(known->lookup(name), isForeignVirtual) || canInheritForeign(*known, name, sourceManager);
        });
    }

    // The base class exists only after instantiation. It can be a foreign one.
    bool canOverrideDependentBase(CXXMethodDecl const& method, SourceManager const& sourceManager)
    {
      auto const& record = *method.getParent();

      if (!record.hasAnyDependentBases() || method.size_overridden_methods() != 0 || method.isStatic() ||
          method.getDescribedFunctionTemplate() != nullptr)
      {
        return false;
      }

      if (method.hasAttr<OverrideAttr>() || method.hasAttr<FinalAttr>())
      {
        return true;
      }

      auto const* classTemplate = templateOf(record);
      bool isInstantiated = false;

      if (classTemplate != nullptr)
      {
        for (auto const* specialization : classTemplate->specializations())
        {
          for (auto const* instance : specialization->methods())
          {
            if (auto const* pattern = instance->getInstantiatedFromMemberFunction();
                pattern != nullptr && pattern->getCanonicalDecl() == method.getCanonicalDecl())
            {
              isInstantiated = true;

              if (hasForeignOverride(*instance, sourceManager))
              {
                return true;
              }
            }
          }
        }
      }

      return !isInstantiated && canInheritForeign(record, method.getDeclName(), sourceManager);
    }

    // An explicit specialization cannot rename what the primary template declares, and users of
    // a specialized class expect the members of the primary template.
    bool isNamedByPrimaryTemplate(FunctionDecl const& function)
    {
      if (function.getTemplateSpecializationKind() == TSK_ExplicitSpecialization)
      {
        return true;
      }

      auto const* specialization = dyn_cast<ClassTemplateSpecializationDecl>(function.getDeclContext());

      if (specialization == nullptr || specialization->getTemplateSpecializationKind() != TSK_ExplicitSpecialization)
      {
        return false;
      }

      auto const* primary = specialization->getSpecializedTemplate()->getTemplatedDecl()->getDefinition();

      // Without a definition, only the users of the template know its members. A partial specialization often
      // takes the place of the definition.
      if (primary == nullptr)
      {
        return !isa<ClassTemplatePartialSpecializationDecl>(specialization);
      }

      return llvm::any_of(primary->lookup(function.getDeclName()),
                          [](NamedDecl const* declaration) { return declaration->getAsFunction() != nullptr; });
    }
    bool acceptsArgumentCount(FunctionDecl const& function, CallExpr const& call)
    {
      auto const hasPack = [](Expr const* argument) { return isa<PackExpansionExpr>(argument); };
      auto const isPack = [](ParmVarDecl const* parameter) { return parameter->isParameterPack(); };
      auto const count = call.getNumArgs();
      return llvm::any_of(call.arguments(), hasPack) ||
             (function.getMinRequiredExplicitArguments() <= count &&
              (count <= function.getNumNonObjectParams() || function.isVariadic() ||
               llvm::any_of(function.parameters(), isPack)));
    }
  } // namespace

  StringRef matchedTypeName(QualType type, ArrayRef<StringRef> names)
  {
    if (type.isNull() || names.empty())
    {
      return {};
    }

    type = type.getCanonicalType().getUnqualifiedType();
    NamedDecl const* declaration = nullptr;

    if (auto const* record = type->getAsCXXRecordDecl(); record != nullptr)
    {
      declaration = record;

      if (auto const* specialization = dyn_cast<ClassTemplateSpecializationDecl>(record); specialization != nullptr)
      {
        declaration = specialization->getSpecializedTemplate();
      }
    }
    else if (auto const* specialization = type->getAs<TemplateSpecializationType>(); specialization != nullptr)
    {
      declaration = specialization->getTemplateName().getAsTemplateDecl();
    }

    if (declaration == nullptr)
    {
      return {};
    }

    if (auto const* identifier = declaration->getIdentifier();
        identifier != nullptr &&
        std::ranges::none_of(names, [identifier](StringRef name) { return name.ends_with(identifier->getName()); }))
    {
      return {};
    }

    auto const* name =
      llvm::find_if(names, [declaration](StringRef candidate) { return hasQualifiedName(*declaration, candidate); });
    return name != names.end() ? *name : StringRef{};
  }

  bool isProjectOwnedNamedFunction(FunctionDecl const& function, SourceManager const& sourceManager)
  {
    SourceLocation const location = sourceManager.getExpansionLoc(function.getLocation());
    return !function.isImplicit() && function.getIdentifier() != nullptr && !function.getName().empty() &&
           location.isValid() && !sourceManager.isInSystemHeader(location);
  }

  FunctionDecl const& sourceFunctionDeclaration(FunctionDecl const& function)
  {
    FunctionDecl const* sourceFunction = &function;

    while (sourceFunction->getTemplateSpecializationKind() != TSK_ExplicitSpecialization)
    {
      if (FunctionDecl const* pattern = sourceFunction->getTemplateInstantiationPattern();
          pattern != nullptr && pattern != sourceFunction)
      {
        sourceFunction = pattern;
        continue;
      }

      if (FunctionDecl const* memberPattern = sourceFunction->getInstantiatedFromMemberFunction();
          memberPattern != nullptr && memberPattern != sourceFunction)
      {
        sourceFunction = memberPattern;
        continue;
      }

      break;
    }

    return *sourceFunction->getCanonicalDecl();
  }

  CallCandidates callCandidates(CallExpr const& call)
  {
    auto const* callee = call.getCallee()->IgnoreParenImpCasts();
    auto res = CallCandidates{};
    auto const append = [&](NamedDecl const& declaration)
    {
      if (auto const* function = declaration.getUnderlyingDecl()->getAsFunction();
          function != nullptr && acceptsArgumentCount(*function, call))
      {
        res.functions.push_back(function);
      }
    };

    if (auto const* overloads = dyn_cast<OverloadExpr>(callee); overloads != nullptr)
    {
      auto const* lookup = dyn_cast<UnresolvedLookupExpr>(overloads);
      res.hasOpenCandidates = lookup != nullptr && lookup->requiresADL();

      for (auto const* declaration : overloads->decls())
      {
        append(*declaration);
      }
    }
    else if (auto const* member = dyn_cast<MemberExpr>(callee); member != nullptr)
    {
      append(*member->getMemberDecl());
    }
    else if (auto const* reference = dyn_cast<DeclRefExpr>(callee); reference != nullptr)
    {
      append(*reference->getDecl());
    }

    return res;
  }

  bool hasRequiredName(FunctionDecl const& function, SourceManager const& sourceManager)
  {
    auto const* method = dyn_cast<CXXMethodDecl>(&function);
    return isNamedByPrimaryTemplate(function) || isRangeAccess(function) || isTupleAccess(function) ||
           (method != nullptr &&
            (hasForeignOverride(*method, sourceManager) || canOverrideDependentBase(*method, sourceManager) ||
             isRecursiveAstVisitorCustomization(*method) || isWinrtStandardInterfaceMethod(*method) ||
             isCoroutineCallback(*method) || isCharacterTraitsMethod(*method)));
  }
} // namespace clang::tidy::aobus::function_naming
