// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ValueTypes.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringSwitch.h>

#include <cstddef>

namespace clang::tidy::aobus
{
  namespace
  {
    bool isZero(TemplateArgument const& argument, ASTContext const& context)
    {
      if (argument.getKind() == TemplateArgument::Integral)
      {
        return argument.getAsIntegral().isZero();
      }

      if (argument.getKind() != TemplateArgument::Expression || argument.getAsExpr()->isValueDependent())
      {
        return false;
      }

      auto const optValue = argument.getAsExpr()->getIntegerConstantExpr(context);
      return optValue && optValue->isZero();
    }

    // A trivial aggregate can still have a member whose constructor publishes its address.
    bool isValueLayer(CXXRecordDecl const& record, bool allowNested)
    {
      auto const* definition = record.getDefinition();
      return definition != nullptr && definition->isCompleteDefinition() && !definition->isInvalidDecl() &&
             !definition->isDependentContext() && !definition->isUnion() && definition->isAggregate() &&
             definition->getNumBases() == 0 && definition->isTrivial() &&
             llvm::all_of(definition->fields(),
                          [allowNested](FieldDecl const* field)
                          {
                            // Different fields can share a class definition but not its qualifiers.
                            auto const type = field->getType();
                            return !type.isVolatileQualified() &&
                                   (type->isArithmeticType() || type->isEnumeralType() ||
                                    (allowNested && type->getAsCXXRecordDecl() != nullptr));
                          });
    }

    // Remembers the classes that it has seen, because nested classes can share their members, as in pair<T, T>.
    bool containsClass(QualType type,
                       llvm::function_ref<bool(CXXRecordDecl const&)> isWanted,
                       llvm::SmallPtrSetImpl<CXXRecordDecl const*>& visited)
    {
      auto const* record = type->getBaseElementTypeUnsafe()->getAsCXXRecordDecl();

      if (record == nullptr || !visited.insert(record->getCanonicalDecl()).second)
      {
        return false;
      }

      auto const search = [&](QualType part) { return containsClass(part, isWanted, visited); };
      return isWanted(*record) ||
             (record->hasDefinition() &&
              (llvm::any_of(record->bases(), [&](CXXBaseSpecifier const& base) { return search(base.getType()); }) ||
               llvm::any_of(record->fields(), [&](FieldDecl const* field) { return search(field->getType()); })));
    }
  } // namespace

  bool hasOnlyValueAggregates(QualType type)
  {
    // Array bindings are limited to flat elements.
    return !containsClass(type,
                          [type](CXXRecordDecl const& record)
                          { return type.isVolatileQualified() || !isValueLayer(record, !type->isArrayType()); });
  }

  // Iterators, views and allocator policies can name an element type without storing it.
  ArrayRef<TemplateArgument> standardValueArguments(NamedDecl const* decl, ArrayRef<TemplateArgument> arguments)
  {
    if (decl == nullptr || !decl->isInStdNamespace())
    {
      return {};
    }

    // An empty array stores nothing.
    if (decl->getName() == "array" && arguments.size() > 1 && isZero(arguments[1], decl->getASTContext()))
    {
      return {};
    }

    auto const count = llvm::StringSwitch<std::size_t>{decl->getName()}
                         .Cases({"optional", "array", "vector", "deque", "list", "forward_list"}, 1)
                         .Cases({"inplace_vector", "hive", "indirect", "polymorphic"}, 1)
                         .Cases({"queue", "stack", "priority_queue"}, 1)
                         .Cases({"set", "multiset", "unordered_set", "unordered_multiset"}, 1)
                         .Cases({"flat_set", "flat_multiset"}, 1)
                         .Cases({"pair", "expected", "map", "multimap", "unordered_map", "unordered_multimap"}, 2)
                         .Cases({"flat_map", "flat_multimap"}, 2)
                         .Cases({"tuple", "variant"}, arguments.size())
                         .Default(0);
    return arguments.take_front(count);
  }

  QualType typeArgumentAt(ArrayRef<TemplateArgument> arguments, std::size_t index)
  {
    return index < arguments.size() && arguments[index].getKind() == TemplateArgument::Type
             ? arguments[index].getAsType()
             : QualType{};
  }

  SmallVector<QualType, 4> typeArguments(ArrayRef<TemplateArgument> arguments)
  {
    auto types = SmallVector<QualType, 4>{};

    for (auto const& argument : arguments)
    {
      if (argument.getKind() == TemplateArgument::Type)
      {
        types.push_back(argument.getAsType());
      }
      else if (argument.getKind() == TemplateArgument::Pack)
      {
        types.append(typeArguments(argument.pack_elements()));
      }
    }

    return types;
  }

  bool containsClass(QualType type, llvm::function_ref<bool(CXXRecordDecl const&)> isWanted)
  {
    auto visited = llvm::SmallPtrSet<CXXRecordDecl const*, 8>{};
    return containsClass(type, isWanted, visited);
  }
} // namespace clang::tidy::aobus
