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
  } // namespace

  // Even a trivial aggregate can contain a member that publishes its address during construction.
  bool isFlatValueAggregate(CXXRecordDecl const& record)
  {
    auto const* definition = record.getDefinition();
    return definition != nullptr && definition->isAggregate() && definition->getNumBases() == 0 &&
           definition->isTrivial() &&
           llvm::all_of(definition->fields(),
                        [](FieldDecl const* field)
                        {
                          auto const type = field->getType();
                          return !type.isVolatileQualified() && (type->isArithmeticType() || type->isEnumeralType());
                        });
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
} // namespace clang::tidy::aobus
