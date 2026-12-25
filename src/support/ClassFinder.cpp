// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ClassFinder.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/TemplateName.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLFunctionalExtras.h>

namespace clang::tidy::aobus
{
  TemplateSpecialization getSpecialization(QualType type)
  {
    if (auto const* specialization = type->getAs<TemplateSpecializationType>(); specialization != nullptr)
    {
      return {
        .declaration = specialization->getTemplateName().getAsTemplateDecl(),
        .arguments = specialization->template_arguments(),
      };
    }

    if (auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(type->getAsCXXRecordDecl());
        specialization != nullptr)
    {
      return {
        .declaration = specialization->getSpecializedTemplate(),
        .arguments = specialization->getTemplateArgs().asArray(),
      };
    }

    return {};
  }

  namespace
  {
    ArrayRef<TemplateArgument> ownArguments(Decl const& declaration)
    {
      if (auto const* function = dyn_cast<FunctionDecl>(&declaration); function != nullptr)
      {
        auto const* arguments = function->getTemplateSpecializationArgs();
        return arguments != nullptr ? arguments->asArray() : ArrayRef<TemplateArgument>{};
      }

      if (auto const* variable = dyn_cast<VarTemplateSpecializationDecl>(&declaration); variable != nullptr)
      {
        return variable->getTemplateArgs().asArray();
      }

      auto const* record = dyn_cast<ClassTemplateSpecializationDecl>(&declaration);
      return record != nullptr ? record->getTemplateArgs().asArray() : ArrayRef<TemplateArgument>{};
    }

    // Lets Clang's own visitor find the direct parts of a type, whatever its kind.
    //
    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    class ComponentVisitor final : public RecursiveASTVisitor<ComponentVisitor>
    {
    public:
      explicit ComponentVisitor(llvm::function_ref<void(QualType, bool)> function)
        : _function{function}
      {
      }

      void visitParts(QualType type)
      {
        _isPointer = !type->getPointeeType().isNull() && !type->isMemberPointerType();
        RecursiveASTVisitor::TraverseType(type);
        _isPointer = false;

        if (auto const* declaration = type->getAsTagDecl(); declaration != nullptr)
        {
          visitArguments(*declaration);
        }
      }

      // The full name of a declaration also contains the arguments of what surrounds it.
      void visitArguments(Decl const& declaration)
      {
        TraverseTemplateArguments(ownArguments(declaration));

        for (auto const* scope = declaration.getDeclContext(); scope != nullptr; scope = scope->getParent())
        {
          auto const& surrounding = *cast<Decl>(scope);
          TraverseTemplateArguments(ownArguments(surrounding));

          // The return type can be a class inside the function, but only the parameters are part of the name.
          if (auto const* function = dyn_cast<FunctionDecl>(&surrounding); function != nullptr)
          {
            llvm::for_each(
              function->parameters(), [this](ParmVarDecl const* parameter) { TraverseType(parameter->getType()); });
          }
        }
      }

      bool TraverseType(QualType type, bool /*withQualifier*/ = true)
      {
        if (!type.isNull())
        {
          _function(type, _isPointer);
        }

        return true;
      }

      bool TraverseTypeLoc(TypeLoc type, bool /*withQualifier*/ = true) { return TraverseType(type.getType()); }

      bool TraverseTemplateName(TemplateName name)
      {
        if (auto const* declaration = name.getAsTemplateDecl(); declaration != nullptr)
        {
          visitArguments(*declaration);
        }

        return RecursiveASTVisitor::TraverseTemplateName(name);
      }

      bool TraverseTemplateArgument(TemplateArgument const& argument)
      {
        if (argument.getKind() == TemplateArgument::Declaration)
        {
          TraverseType(argument.getAsDecl()->getType());
          visitArguments(*argument.getAsDecl());
        }
        else if (argument.getKind() == TemplateArgument::StructuralValue)
        {
          TraverseType(argument.getStructuralValueType());
        }

        return RecursiveASTVisitor::TraverseTemplateArgument(argument);
      }

    private:
      llvm::function_ref<void(QualType, bool)> _function;
      bool _isPointer = false;
    };
  } // namespace

  void forEachComponent(QualType type, llvm::function_ref<void(QualType, bool)> function)
  {
    ComponentVisitor{function}.visitParts(type.getCanonicalType());
  }

  void forEachTypeArgument(NamedDecl const& declaration, llvm::function_ref<void(QualType)> function)
  {
    ComponentVisitor{[&](QualType type, bool /*isPointee*/) { function(type); }}.visitArguments(declaration);
  }

  void ClassFinder::visit(QualType type, bool isPointee)
  {
    type = type.getCanonicalType();

    // Nested types can share their arguments, as in pair<T, T>.
    if (!_visited.insert({type.getAsOpaquePtr(), isPointee}).second)
    {
      return;
    }

    if (auto const* record = type->getAsCXXRecordDecl(); record != nullptr)
    {
      _function(*record, isPointee);
    }

    forEachComponent(type, [this](QualType component, bool isBehindPointer) { visit(component, isBehindPointer); });
  }
} // namespace clang::tidy::aobus
