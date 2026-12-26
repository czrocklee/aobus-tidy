// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "TypeTraits.h"

#include "analysis/SemaQuery.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/TemplateName.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Sema/DeclSpec.h>
#include <clang/Sema/Lookup.h>
#include <clang/Sema/Ownership.h>
#include <clang/Sema/Sema.h>
#include <llvm/ADT/STLExtras.h>

#include <optional>

namespace clang::tidy::aobus
{
  std::optional<bool> evaluateStandardTrait(StringRef name, ArrayRef<QualType> arguments, ASTContext const& context)
  {
    auto* sema = semaFor(context);

    if (sema == nullptr || sema->getStdNamespace() == nullptr ||
        llvm::any_of(arguments, [](QualType type) { return type->isDependentType(); }))
    {
      return std::nullopt;
    }

    auto const query = SemaQuery{*sema, DynTypedNode::create(*context.getTranslationUnitDecl())};
    auto* declaration = query.lookupQualified(sema->getStdNamespace(), name).getAsSingle<ClassTemplateDecl>();

    if (declaration == nullptr)
    {
      return std::nullopt;
    }

    auto const location = SourceLocation{};
    auto written = TemplateArgumentListInfo{location, location};

    for (auto const type : arguments)
    {
      written.addArgument({TemplateArgument{type}, context.getTrivialTypeSourceInfo(type, location)});
    }

    auto const trait = sema->CheckTemplateIdType(
      ElaboratedTypeKeyword::None, TemplateName{declaration}, location, written, nullptr, false);

    if (trait.isNull() || !sema->isCompleteType(location, trait) || trait->getAsCXXRecordDecl() == nullptr)
    {
      return std::nullopt;
    }

    auto found = query.lookupQualified(trait->getAsCXXRecordDecl(), "value");
    auto const value = found.empty() ? ExprError() : sema->BuildDeclarationNameExpr(CXXScopeSpec{}, found, false);

    if (bool result = false;
        value.isUsable() && !query.hasFailed() && value.get()->EvaluateAsBooleanCondition(result, context))
    {
      return result;
    }

    return std::nullopt;
  }
} // namespace clang::tidy::aobus
