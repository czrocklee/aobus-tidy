// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "RaiiHeuristics.h"

#include "ValueTypes.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclFriend.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/Specifiers.h>
#include <llvm/ADT/SmallPtrSet.h>

#include <algorithm>

namespace clang::tidy::aobus
{
  namespace
  {
    // A template declares a defaulted copy constructor even if each instantiation deletes it.
    bool isDeferred(CXXConstructorDecl const& constructor)
    {
      return constructor.isDependentContext() && constructor.isDefaulted() && !constructor.isDeleted();
    }

    template<class Predicate>
    bool hasCopyConstructor(CXXRecordDecl const& record, Predicate predicate)
    {
      return std::ranges::any_of(
        record.ctors(),
        [&predicate](CXXConstructorDecl const* constructor)
        { return constructor->isCopyConstructor() && !constructor->isDeleted() && predicate(*constructor); });
    }

    // In a template, decltype(std::unique_ptr<T>{}) keeps its expression.
    QualType resolveDecltype(QualType type)
    {
      auto const* written = type->getAs<DecltypeType>();

      if (written == nullptr || !type->isDependentType())
      {
        return type;
      }

      auto const* expr = written->getUnderlyingExpr();

      if (auto const* reference = dyn_cast<DeclRefExpr>(expr); reference != nullptr)
      {
        return reference->getDecl()->getType();
      }

      return expr->isPRValue() ? expr->getType() : type;
    }

    bool isFriend(CXXRecordDecl const& record, CXXRecordDecl const& user)
    {
      auto const* pattern = user.getDescribedClassTemplate();
      return std::ranges::any_of(
        record.friends(),
        [&user, pattern](FriendDecl const* declaration)
        {
          auto const* type = declaration->getFriendType();
          auto const* named = declaration->getFriendDecl();
          return (type != nullptr && declaresSameEntity(type->getType()->getAsRecordDecl(), &user)) ||
                 (named != nullptr && pattern != nullptr && declaresSameEntity(named, pattern));
        });
    }

    // Whether the copy constructor of a class with such a member or base is deleted.
    // Clang declares an implicit copy constructor only when it needs one.
    bool isNoncopyable(QualType type, CXXRecordDecl const& user, AccessSpecifier accessible)
    {
      auto const* record = type->getBaseElementTypeUnsafe()->getAsCXXRecordDecl();
      record = record != nullptr ? record->getDefinition() : nullptr;

      if (record == nullptr || record->isDependentContext())
      {
        return false;
      }

      if (record->needsImplicitCopyConstructor())
      {
        return record->defaultedCopyConstructorIsDeleted();
      }

      return !hasCopyConstructor(*record,
                                 [&](CXXConstructorDecl const& constructor)
                                 { return constructor.getAccess() <= accessible || isFriend(*record, user); });
    }

    bool containsNoncopyable(CXXRecordDecl const& record)
    {
      return std::ranges::any_of(record.fields(),
                                 [&record](FieldDecl const* field)
                                 { return isNoncopyable(field->getType(), record, AS_public); }) ||
             std::ranges::any_of(record.bases(),
                                 [&record](CXXBaseSpecifier const& base)
                                 { return isNoncopyable(base.getType(), record, AS_protected); });
    }
  } // namespace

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
    auto visited = llvm::SmallPtrSet<Type const*, 8>{};
    return matchesResource(type, context, Requirement::Scoped, visited);
  }

  bool RaiiHeuristics::matchesResource(QualType type,
                                       ASTContext& context,
                                       Requirement requirement,
                                       llvm::SmallPtrSetImpl<Type const*>& visited) const
  {
    if (type.isNull())
    {
      return false;
    }

    while (requirement == Requirement::Scoped && (type->isPointerType() || type->isReferenceType()))
    {
      type = type->getPointeeType();
    }

    type = resolveDecltype(type);

    // An array without elements stores nothing.
    if (auto const* array = context.getAsConstantArrayType(type); array != nullptr && array->getSize().isZero())
    {
      return false;
    }

    type = context.getBaseElementType(type);

    // In tuple<T, T> the two arguments can share an arbitrarily large subtree.
    if (!visited.insert(type.getCanonicalType().getTypePtr()).second)
    {
      return false;
    }

    // A dependent wrapper has template arguments even before it has a record declaration.
    auto const desugared = type.getDesugaredType(context);
    NamedDecl const* decl = desugared->getAsCXXRecordDecl();
    auto arguments = ArrayRef<TemplateArgument>{};

    if (auto const* specialization = desugared->getAs<TemplateSpecializationType>(); specialization != nullptr)
    {
      decl = specialization->getTemplateName().getAsTemplateDecl();
      arguments = specialization->template_arguments();
    }
    else if (auto const* record = dyn_cast_or_null<ClassTemplateSpecializationDecl>(decl); record != nullptr)
    {
      decl = record->getSpecializedTemplate();
      arguments = record->getTemplateArgs().asArray();
    }

    if (decl == nullptr)
    {
      return false;
    }

    if (auto const* record = desugared->getAsCXXRecordDecl(); requirement != Requirement::Scoped && record != nullptr &&
                                                              record->hasDefinition() && !record->isInStdNamespace() &&
                                                              isRaiiOwner(*record->getDefinition(), visited))
    {
      return true;
    }

    auto const name = decl->getName();
    bool const standard = decl->isInStdNamespace();

    if (standard)
    {
      if (name == "unique_ptr" || name == "future" || name == "lock_guard" || name == "unique_lock" ||
          name == "shared_lock" || name == "scoped_lock")
      {
        return true;
      }

      if (name == "shared_ptr")
      {
        return requirement != Requirement::NoncopyableOwner;
      }
    }

    // Only propagate implicit copy deletion through wrappers whose copyability
    // depends on every element, not through arbitrary templates or views.
    if (requirement == Requirement::NoncopyableOwner)
    {
      if (!standard || (name != "tuple" && name != "variant" && name != "pair" && name != "optional"))
      {
        return false;
      }
    }
    else if (hasConfiguredNames() && matchesConfiguredName(decl->getQualifiedNameAsString()))
    {
      return true;
    }
    else if (requirement == Requirement::Owned)
    {
      arguments = standardValueArguments(decl, arguments);
    }

    auto const isRaiiArgument = [this, &context, requirement, &visited](
                                  this auto const& self, TemplateArgument const& argument) -> bool
    {
      if (argument.getKind() == TemplateArgument::Pack)
      {
        return std::ranges::any_of(argument.pack_elements(), self);
      }

      return argument.getKind() == TemplateArgument::Type &&
             matchesResource(argument.getAsType(), context, requirement, visited);
    };
    return std::ranges::any_of(arguments, isRaiiArgument);
  }

  bool RaiiHeuristics::isRaiiOwner(CXXRecordDecl const& record) const
  {
    auto visited = llvm::SmallPtrSet<Type const*, 8>{};
    return isRaiiOwner(record, visited);
  }

  bool RaiiHeuristics::isRaiiOwner(CXXRecordDecl const& record, llvm::SmallPtrSetImpl<Type const*>& visited) const
  {
    if (hasCopyConstructor(record,
                           [](CXXConstructorDecl const& constructor)
                           { return constructor.getAccess() != AS_private && !isDeferred(constructor); }))
    {
      return false;
    }

    // Clang can defer declaring a template's implicit copy constructor until instantiation.
    bool const isImplicit = record.needsImplicitCopyConstructor();
    bool const deferredCopy =
      record.isDependentContext() &&
      (isImplicit || hasCopyConstructor(record,
                                        [](CXXConstructorDecl const& constructor)
                                        { return constructor.getAccess() != AS_private && isDeferred(constructor); }));
    bool const deletedCopy = deferredCopy
                               ? (isImplicit && record.hasUserDeclaredMoveOperation()) || containsNoncopyable(record)
                               : !isImplicit || record.defaultedCopyConstructorIsDeleted();

    if (!deletedCopy && !deferredCopy)
    {
      return false;
    }

    auto const requirement = deletedCopy ? Requirement::Owned : Requirement::NoncopyableOwner;
    auto const ownsResource = [this, &record, requirement, &visited](QualType type)
    { return matchesResource(type, record.getASTContext(), requirement, visited); };
    return (deletedCopy &&
            std::ranges::any_of(record.methods(),
                                [](CXXMethodDecl const* method)
                                { return isa<CXXDestructorDecl>(method) && method->isUserProvided(); })) ||
           std::ranges::any_of(
             record.fields(), [&](FieldDecl const* field) { return ownsResource(field->getType()); }) ||
           std::ranges::any_of(
             record.bases(), [&](CXXBaseSpecifier const& base) { return ownsResource(base.getType()); });
  }
} // namespace clang::tidy::aobus
