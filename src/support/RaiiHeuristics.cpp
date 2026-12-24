// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "RaiiHeuristics.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>

#include <algorithm>

namespace clang::tidy::aobus
{
  bool containsQualifiedName(ArrayRef<StringRef> names, StringRef qualifiedName)
  {
    return std::ranges::any_of(names,
                               [qualifiedName](StringRef name)
                               {
                                 name.consume_front("::");
                                 return name == qualifiedName;
                               });
  }

  RaiiHeuristics::RaiiHeuristics(ClangTidyCheck::OptionsView const& options)
    : _types{utils::options::parseStringList(options.get("RaiiTypes", ""))}
    , _suffixes{utils::options::parseStringList(options.get("RaiiSuffixes", ""))}
  {
  }

  void RaiiHeuristics::storeOptions(ClangTidyCheck::OptionsView const& options, ClangTidyOptions::OptionMap& map) const
  {
    options.store(map, "RaiiTypes", utils::options::serializeStringList(_types));
    options.store(map, "RaiiSuffixes", utils::options::serializeStringList(_suffixes));
  }

  bool RaiiHeuristics::matchesConfiguredName(StringRef name) const
  {
    return containsQualifiedName(_types, name) ||
           std::ranges::any_of(_suffixes, [name](StringRef suffix) { return name.ends_with(suffix); });
  }

  bool RaiiHeuristics::isScopedOrRaiiType(QualType type, ASTContext& context) const
  {
    if (type.isNull())
    {
      return false;
    }

    while (type->isPointerType() || type->isReferenceType())
    {
      type = type->getPointeeType();
    }

    auto const matchesType = [this](NamedDecl const& decl)
    {
      if (decl.isInStdNamespace())
      {
        if (auto const name = decl.getName(); name == "unique_ptr" || name == "shared_ptr" || name == "future" ||
                                              name == "lock_guard" || name == "unique_lock" || name == "shared_lock" ||
                                              name == "scoped_lock")
        {
          return true;
        }
      }

      return hasConfiguredNames() && matchesConfiguredName(decl.getQualifiedNameAsString());
    };
    auto const isRaiiArgument = [this, &context](TemplateArgument const& argument)
    { return argument.getKind() == TemplateArgument::Type && isScopedOrRaiiType(argument.getAsType(), context); };

    // A dependent wrapper has template arguments even before it has a record declaration.
    auto const desugared = type.getDesugaredType(context);

    if (auto const* specialization = desugared->getAs<TemplateSpecializationType>(); specialization != nullptr)
    {
      auto const* decl = specialization->getTemplateName().getAsTemplateDecl();

      if ((decl != nullptr && matchesType(*decl)) ||
          std::ranges::any_of(specialization->template_arguments(), isRaiiArgument))
      {
        return true;
      }
    }

    auto const* record = desugared->getAsCXXRecordDecl();

    if (auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(record);
        specialization != nullptr)
    {
      return matchesType(*specialization->getSpecializedTemplate()) ||
             std::ranges::any_of(specialization->getTemplateArgs().asArray(), isRaiiArgument);
    }

    return record != nullptr && matchesType(*record);
  }

  bool RaiiHeuristics::isRaiiOwner(CXXRecordDecl const& record) const
  {
    if (!std::ranges::any_of(record.ctors(),
                             [](CXXConstructorDecl const* ctor)
                             { return ctor->isCopyConstructor() && ctor->isDeleted(); }))
    {
      return false;
    }

    // isScopedOrRaiiType follows pointers and references, but a member of either
    // kind alone is not evidence that this class owns the resource.
    auto const ownsResource = [this, &record](QualType type)
    { return !type->isPointerType() && !type->isReferenceType() && isScopedOrRaiiType(type, record.getASTContext()); };
    return std::ranges::any_of(record.methods(),
                               [](CXXMethodDecl const* method)
                               { return isa<CXXDestructorDecl>(method) && method->isUserProvided(); }) ||
           std::ranges::any_of(
             record.fields(), [&](FieldDecl const* field) { return ownsResource(field->getType()); }) ||
           std::ranges::any_of(
             record.bases(), [&](CXXBaseSpecifier const& base) { return ownsResource(base.getType()); });
  }
} // namespace clang::tidy::aobus
