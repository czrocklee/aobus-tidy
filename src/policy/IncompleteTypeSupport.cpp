// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#include "IncompleteTypeSupport.h"

#include <clang/AST/Attr.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclFriend.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/SmallVector.h>

namespace clang::tidy::aobus
{
  namespace
  {
    // Finds a construct whose substitution can look into a class argument. Pointers, references, function types and
    // the arguments of most templates only name it.
    //
    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    class LookupFinder : public RecursiveASTVisitor<LookupFinder>
    {
    public:
      // If the template parameters stand for pointers and other scalars, their size is known.
      explicit LookupFinder(bool hasScalarArguments = false)
        : _hasScalarArguments{hasScalarArguments}
      {
      }

      bool hasFound() const { return _hasFound; }

      bool VisitDependentNameTypeLoc(DependentNameTypeLoc /*typeLoc*/) { return tryContinue(); }

      bool VisitUnaryTransformTypeLoc(UnaryTransformTypeLoc /*typeLoc*/) { return tryContinue(); }

      bool VisitAutoTypeLoc(AutoTypeLoc typeLoc) { return !typeLoc.isConstrained() || tryContinue(); }

      bool VisitTemplateSpecializationTypeLoc(TemplateSpecializationTypeLoc typeLoc)
      {
        auto const* declaration = typeLoc.getTypePtr()->getTemplateName().getAsTemplateDecl();
        return (declaration != nullptr && acceptsIncompleteArguments(*declaration)) || tryContinue();
      }

      bool VisitExpr(Expr* expr)
      {
        if (!expr->isInstantiationDependent())
        {
          return true;
        }

        // An array bound such as N or 2 * N depends only on a value.
        return (isValue(*expr) && !expr->isTypeDependent()) || tryContinue();
      }

    private:
      // Always false: one such construct is enough.
      bool tryContinue()
      {
        _hasFound = true;
        return false;
      }

      bool isValue(Expr const& expr) const
      {
        if (auto const* reference = dyn_cast<DeclRefExpr>(&expr); reference != nullptr)
        {
          return isa<NonTypeTemplateParmDecl>(reference->getDecl());
        }

        if (auto const* size = dyn_cast<UnaryExprOrTypeTraitExpr>(&expr); size != nullptr)
        {
          return _hasScalarArguments && size->isArgumentType() && isa<TemplateTypeParmType>(size->getArgumentType());
        }

        return isa<ParenExpr, UnaryOperator, BinaryOperator, ConditionalOperator, ImplicitCastExpr>(expr);
      }

      bool _hasScalarArguments;
      bool _hasFound = false;
    };

    bool isIndependent(TypeSourceInfo const* type, bool hasScalarArguments = false)
    {
      auto finder = LookupFinder{hasScalarArguments};
      return type == nullptr || (finder.TraverseTypeLoc(type->getTypeLoc()) && !finder.hasFound());
    }

    bool isIndependent(Expr const* expr)
    {
      return expr == nullptr || !expr->isInstantiationDependent();
    }

    bool hasIndependentAlignment(Decl const& declaration, bool hasScalarArguments)
    {
      return llvm::none_of(declaration.specific_attrs<AlignedAttr>(),
                           [&](AlignedAttr const* attribute)
                           {
                             return attribute->isAlignmentDependent() &&
                                    (!hasScalarArguments || attribute->isAlignmentExpr() ||
                                     !isa<TemplateTypeParmType>(attribute->getAlignmentType()->getType()));
                           });
    }

    // Instantiating a class instantiates the declarations of its members, but not their bodies.
    bool isIndependentMember(Decl const& member, bool hasScalarArguments)
    {
      if (member.isImplicit() || isa<AccessSpecDecl,
                                     EmptyDecl,
                                     UsingDecl,
                                     UsingShadowDecl,
                                     UnresolvedUsingValueDecl,
                                     UnresolvedUsingTypenameDecl>(member))
      {
        return true;
      }

      // A member that uses these as values is examined with its own type.
      if (isa<CXXRecordDecl, ClassTemplateDecl>(member))
      {
        return true;
      }

      if (auto const* function = member.getAsFunction(); function != nullptr)
      {
        return isIndependent(function->getTypeSourceInfo());
      }

      if (auto const* field = dyn_cast<FieldDecl>(&member); field != nullptr)
      {
        return isIndependent(field->getTypeSourceInfo(), hasScalarArguments) && isIndependent(field->getBitWidth()) &&
               isIndependent(field->getInClassInitializer()) && hasIndependentAlignment(*field, hasScalarArguments);
      }

      if (auto const* variable = dyn_cast<VarDecl>(&member); variable != nullptr)
      {
        return isIndependent(variable->getTypeSourceInfo()) && isIndependent(variable->getInit()) &&
               !(variable->isConstexpr() && variable->getType()->isDependentType());
      }

      if (auto const* alias = dyn_cast<TypedefNameDecl>(&member); alias != nullptr)
      {
        return isIndependent(alias->getTypeSourceInfo());
      }

      if (auto const* assertion = dyn_cast<StaticAssertDecl>(&member); assertion != nullptr)
      {
        return isIndependent(assertion->getAssertExpr());
      }

      if (auto const* enumeration = dyn_cast<EnumDecl>(&member); enumeration != nullptr)
      {
        return isIndependent(enumeration->getIntegerTypeSourceInfo()) &&
               llvm::all_of(enumeration->enumerators(),
                            [](EnumConstantDecl const* enumerator)
                            { return isIndependent(enumerator->getInitExpr()); });
      }

      if (auto const* declaration = dyn_cast<FriendDecl>(&member); declaration != nullptr)
      {
        auto const* function =
          declaration->getFriendDecl() != nullptr ? declaration->getFriendDecl()->getAsFunction() : nullptr;
        return isIndependent(function != nullptr ? function->getTypeSourceInfo() : declaration->getFriendType());
      }

      return false;
    }

    // The arguments of a partial specialization can look into the class to decide whether it matches.
    bool hasIndependentSelection(ClassTemplateDecl const& declaration)
    {
      auto partials = llvm::SmallVector<ClassTemplatePartialSpecializationDecl*, 4>{};
      declaration.getPartialSpecializations(partials);
      return llvm::none_of(partials,
                           [](ClassTemplatePartialSpecializationDecl* partial)
                           {
                             auto finder = LookupFinder{};
                             return partial->hasAssociatedConstraints() ||
                                    !llvm::all_of(partial->getTemplateArgsAsWritten()->arguments(),
                                                  [&](TemplateArgumentLoc const& argument)
                                                  { return finder.TraverseTemplateArgumentLoc(argument); }) ||
                                    finder.hasFound();
                           });
    }

    class InstantiationExaminer final
    {
    public:
      explicit InstantiationExaminer(llvm::function_ref<bool(TemplateDecl const&)> isTrusted)
        : _isTrusted{isTrusted}
      {
      }

      bool accepts(QualType type)
      {
        auto const* element = type.getCanonicalType()->getBaseElementTypeUnsafe();
        auto const* record = element->getAsCXXRecordDecl();

        if (record == nullptr || !_visited.insert(element).second)
        {
          return true;
        }

        auto const* specialization = dyn_cast<ClassTemplateSpecializationDecl>(record);

        if (specialization != nullptr && _isTrusted(*specialization->getSpecializedTemplate()))
        {
          return true;
        }

        if (record->isInStdNamespace())
        {
          return specialization == nullptr || acceptsAll(specialization->getTemplateArgs().asArray());
        }

        auto const* definition = record->getDefinition();
        auto const* pattern = definition != nullptr ? definition->getTemplateInstantiationPattern() : nullptr;

        // Other classes do not depend on the arguments.
        if (pattern == nullptr)
        {
          return true;
        }

        bool const hasScalarArguments =
          specialization != nullptr && llvm::none_of(specialization->getTemplateArgs().asArray(),
                                                     [](TemplateArgument const& argument)
                                                     {
                                                       return argument.getKind() == TemplateArgument::Pack ||
                                                              (argument.getKind() == TemplateArgument::Type &&
                                                               !argument.getAsType()->isScalarType());
                                                     });
        return (specialization == nullptr || hasIndependentSelection(*specialization->getSpecializedTemplate())) &&
               hasIndependentAlignment(*pattern, hasScalarArguments) &&
               llvm::all_of(pattern->decls(),
                            [&](Decl const* member) { return isIndependentMember(*member, hasScalarArguments); }) &&
               llvm::all_of(pattern->bases(),
                            [](CXXBaseSpecifier const& base) { return isIndependent(base.getTypeSourceInfo()); }) &&
               llvm::all_of(
                 definition->bases(), [this](CXXBaseSpecifier const& base) { return accepts(base.getType()); }) &&
               llvm::all_of(definition->fields(), [this](FieldDecl const* field) { return accepts(field->getType()); });
      }

    private:
      bool acceptsAll(llvm::ArrayRef<TemplateArgument> arguments)
      {
        return llvm::all_of(arguments,
                            [this](TemplateArgument const& argument)
                            {
                              return argument.getKind() == TemplateArgument::Pack
                                       ? acceptsAll(argument.pack_elements())
                                       : argument.getKind() != TemplateArgument::Type || accepts(argument.getAsType());
                            });
      }

      llvm::function_ref<bool(TemplateDecl const&)> _isTrusted;
      llvm::SmallPtrSet<Type const*, 8> _visited;
    };

    // A member template of a class template specialization keeps its body in the original template.
    FunctionTemplateDecl const& originalTemplate(FunctionTemplateDecl const& declaration)
    {
      auto const* original = &declaration;

      while (original->getInstantiatedFromMemberTemplate() != nullptr)
      {
        original = original->getInstantiatedFromMemberTemplate();
      }

      return *original;
    }

    bool hasIndependentSignature(FunctionTemplateDecl const& declaration)
    {
      auto const& original = originalTemplate(declaration);
      return !original.getTemplatedDecl()->getReturnType()->isUndeducedType() && acceptsIncompleteArguments(original) &&
             llvm::all_of(original.redecls(),
                          [](RedeclarableTemplateDecl const* redeclaration)
                          {
                            auto const* function = cast<FunctionTemplateDecl>(redeclaration)->getTemplatedDecl();
                            return isIndependent(function->getTypeSourceInfo());
                          });
    }
  } // namespace

  bool acceptsIncompleteArguments(TemplateDecl const& declaration)
  {
    // Only a different declaration may add a default argument.
    for (auto const* redeclaration : declaration.redecls())
    {
      auto const* templateDecl = cast<TemplateDecl>(redeclaration);
      auto finder = LookupFinder{};

      if (templateDecl->hasAssociatedConstraints() ||
          !llvm::all_of(*templateDecl->getTemplateParameters(),
                        [&](NamedDecl* parameter) { return finder.TraverseDecl(parameter); }) ||
          finder.hasFound())
      {
        return false;
      }
    }

    auto const* alias = dyn_cast<TypeAliasTemplateDecl>(&declaration);
    return alias == nullptr || isIndependent(alias->getTemplatedDecl()->getTypeSourceInfo());
  }

  bool acceptsIncompleteInstantiation(QualType type, llvm::function_ref<bool(TemplateDecl const&)> isTrusted)
  {
    return InstantiationExaminer{isTrusted}.accepts(type);
  }

  bool isOpaqueTemplate(FunctionDecl const& function)
  {
    auto const* primary = function.getPrimaryTemplate();
    return primary != nullptr && !originalTemplate(*primary).getTemplatedDecl()->isDefined() &&
           hasIndependentSignature(*primary) &&
           llvm::all_of(*primary->getTemplateParameters(),
                        [](NamedDecl const* parameter)
                        {
                          auto const* type = dyn_cast<TemplateTypeParmDecl>(parameter);
                          return type != nullptr && !type->hasDefaultArgument();
                        });
  }

  bool hasOnlyIndependentOverloads(FunctionDecl const& function)
  {
    return llvm::all_of(function.getDeclContext()->getRedeclContext()->lookup(function.getDeclName()),
                        [](NamedDecl const* found)
                        {
                          auto const* overload = dyn_cast<FunctionTemplateDecl>(found->getUnderlyingDecl());
                          return overload == nullptr || hasIndependentSignature(*overload);
                        });
  }
} // namespace clang::tidy::aobus
