// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/Type.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLFunctionalExtras.h>

#include <set>
#include <utility>

namespace clang
{
  class CXXRecordDecl;
  class NamedDecl;
  class TemplateArgument;
  class TemplateDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  struct TemplateSpecialization final
  {
    /// Null if the type is not a specialization of a known template.
    TemplateDecl const* declaration = nullptr;
    llvm::ArrayRef<TemplateArgument> arguments;
  };

  TemplateSpecialization getSpecialization(QualType type);

  /// Calls the function for each type that a type is made of, such as an element, a parameter or a template argument.
  /// The flag tells whether it is directly behind a pointer or reference.
  void forEachComponent(QualType type, llvm::function_ref<void(QualType, bool)> function);

  /// Calls the function for each type among the template arguments of a declaration and of what contains it.
  void forEachTypeArgument(NamedDecl const& declaration, llvm::function_ref<void(QualType)> function);

  /// Calls the function for each class that a type names, and whether it is directly behind a pointer or reference.
  class ClassFinder final
  {
  public:
    explicit ClassFinder(llvm::function_ref<void(CXXRecordDecl const&, bool)> function)
      : _function{function}
    {
    }

    void visit(QualType type, bool isPointee = false);

  private:
    llvm::function_ref<void(CXXRecordDecl const&, bool)> _function;
    std::set<std::pair<void*, bool>> _visited;
  };
} // namespace clang::tidy::aobus
