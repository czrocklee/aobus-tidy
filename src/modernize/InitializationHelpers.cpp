// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "InitializationHelpers.h"

#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>

namespace clang::tidy::aobus
{
  CXXRecordDecl const* sourceKnownRecord(QualType type)
  {
    type = type.getCanonicalType();

    if (auto const* record = type->getAsCXXRecordDecl(); record != nullptr)
    {
      return record;
    }

    if (auto const* specialization = type->getAs<TemplateSpecializationType>(); specialization != nullptr)
    {
      if (auto const* classTemplate =
            dyn_cast_or_null<ClassTemplateDecl>(specialization->getTemplateName().getAsTemplateDecl());
          classTemplate != nullptr)
      {
        return classTemplate->getTemplatedDecl();
      }
    }

    return nullptr;
  }

  bool hasInitializerListConstructor(CXXRecordDecl const& record)
  {
    auto const* definition = record.getDefinition();

    if (definition == nullptr)
    {
      return false;
    }

    // ctors() omits constructor templates, which can also win list-initialization overload resolution.
    for (auto const* member : definition->decls())
    {
      if (auto const* inherited = dyn_cast<ConstructorUsingShadowDecl>(member); inherited != nullptr)
      {
        member = inherited->getTargetDecl();
      }

      if (auto const* function = dyn_cast<FunctionTemplateDecl>(member); function != nullptr)
      {
        member = function->getTemplatedDecl();
      }

      auto const* ctor = dyn_cast<CXXConstructorDecl>(member);

      if (ctor == nullptr || ctor->getNumParams() == 0 || ctor->getMinRequiredArguments() > 1)
      {
        continue;
      }

      if (auto const* first = sourceKnownRecord(ctor->getParamDecl(0)->getType().getNonReferenceType());
          first != nullptr && first->isInStdNamespace() && first->getName() == "initializer_list")
      {
        return true;
      }
    }

    return false;
  }
} // namespace clang::tidy::aobus
