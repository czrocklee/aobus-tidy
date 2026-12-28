// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "PointerNamingConventionCheck.h"

#include "FunctionNaming.h"
#include "analysis/Declarations.h"
#include "analysis/LookupIndex.h"
#include "analysis/QualifiedNames.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/DeclarationName.h>
#include <clang/AST/Expr.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/ADT/StringSwitch.h>

#include <algorithm>
#include <cctype>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4100)
#endif
    // NOLINTNEXTLINE(readability-identifier-naming) -- AST_MATCHER_P uses one name for a parameter and a private field.
    AST_MATCHER_P(QualType, isManagedType, ArrayRef<StringRef>, names)
    {
      return !function_naming::matchedTypeName(Node.getNonReferenceType(), names).empty();
    }
#ifdef _MSC_VER
#pragma warning(pop)
#endif

    // Returns the type that a standard factory creates, although its declared result depends on the arguments.
    ClassTemplateDecl const* createdPointer(FunctionDecl const& function)
    {
      if (function.getIdentifier() == nullptr || !function.isInStdNamespace())
      {
        return nullptr;
      }

      auto const name =
        llvm::StringSwitch<StringRef>{function.getName()}
          .Cases({"make_unique", "make_unique_for_overwrite"}, "unique_ptr")
          .Cases({"make_shared", "make_shared_for_overwrite", "allocate_shared", "allocate_shared_for_overwrite"},
                 "shared_ptr")
          .Default({});

      if (name.empty())
      {
        return nullptr;
      }

      auto& context = function.getASTContext();
      auto const found = lookupInStd(&context.Idents.get(name), context);
      return found.isSingleResult() ? dyn_cast<ClassTemplateDecl>(found.front()) : nullptr;
    }
  } // namespace

  PointerNamingConventionCheck::PointerNamingConventionCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _managedPointerTypes{
        utils::options::parseStringList(Options.get("ManagedPointerTypes", "::std::shared_ptr;::std::unique_ptr;::std::weak_ptr")),
      }
    , _hungarianPrefixes{utils::options::parseStringList(Options.get("HungarianPrefixes", "p;_p"))}
    , _managedPointerSuffix{Options.get("ManagedPointerSuffix", "Ptr")}
  {
  }

  void PointerNamingConventionCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "ManagedPointerTypes", utils::options::serializeStringList(_managedPointerTypes));
    Options.store(options, "HungarianPrefixes", utils::options::serializeStringList(_hungarianPrefixes));
    Options.store(options, "ManagedPointerSuffix", _managedPointerSuffix);
  }

  void PointerNamingConventionCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    if (_hungarianPrefixes.empty() && _managedPointerSuffix.empty())
    {
      return;
    }

    auto const addMatcher = [this, finder](auto const& type, StringRef id)
    {
      // The implicit variables are the copies of coroutine parameters and the variables behind bindings.
      auto const variable = declaratorDecl(hasType(type), unless(isImplicit()));
      finder->addMatcher(valueDecl(anyOf(variable, bindingDecl(hasType(type)))).bind(id), this);
    };

    if (!_managedPointerTypes.empty())
    {
      addMatcher(isManagedType(_managedPointerTypes), "managed");

      // In a template, the type of auto is not known, but the initializer or the called function can fix it.
      finder->addMatcher(varDecl(hasType(qualType(anyOf(autoType(), references(autoType())))),
                                 hasInitializer(ignoringParenImpCasts(expr(isTypeDependent()).bind("initializer"))),
                                 unless(isInstantiated()))
                           .bind("created"),
                         this);
    }

    auto const raw = qualType(hasUnqualifiedDesugaredType(pointerType()));
    addMatcher(qualType(anyOf(raw, references(raw))), "raw");
  }

  bool PointerNamingConventionCheck::isManagedPointer(Expr const& initializer) const
  {
    if (!function_naming::matchedTypeName(initializer.getType(), _managedPointerTypes).empty())
    {
      return true;
    }

    auto const* call = dyn_cast<CallExpr>(&initializer);
    auto const candidates =
      call != nullptr ? function_naming::callCandidates(*call) : function_naming::CallCandidates{};
    return !candidates.hasOpenCandidates && !candidates.functions.empty() &&
           llvm::all_of(candidates.functions,
                        [this](FunctionDecl const* function)
                        {
                          if (!function_naming::matchedTypeName(
                                 function->getReturnType().getNonReferenceType(), _managedPointerTypes)
                                 .empty())
                          {
                            return true;
                          }

                          auto const* created = createdPointer(*function);
                          return created != nullptr && hasAnyQualifiedName(*created, _managedPointerTypes);
                        });
  }

  void PointerNamingConventionCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* managed = result.Nodes.getNodeAs<ValueDecl>("managed");

    if (auto const* initializer = result.Nodes.getNodeAs<Expr>("initializer");
        initializer != nullptr && isManagedPointer(*initializer))
    {
      managed = result.Nodes.getNodeAs<ValueDecl>("created");
    }

    auto const* decl = managed != nullptr ? managed : result.Nodes.getNodeAs<ValueDecl>("raw");
    auto const& sm = *result.SourceManager;

    if (decl == nullptr || decl->getIdentifier() == nullptr || decl->getName().empty() ||
        decl->isPlaceholderVar(getLangOpts()) || sm.isInSystemHeader(decl->getLocation()) ||
        sm.isMacroBodyExpansion(decl->getLocation()))
    {
      return;
    }

    auto const name = decl->getName();
    auto const prefix =
      std::ranges::find_if(_hungarianPrefixes,
                           [name](StringRef candidate)
                           {
                             return name.starts_with(candidate) && name.size() > candidate.size() &&
                                    std::isupper(static_cast<unsigned char>(name[candidate.size()])) != 0;
                           });
    // The suffix alone is a complete name.
    auto const matchesSuffix = [this, managed](StringRef words)
    {
      return words.ends_with(_managedPointerSuffix) ||
             (managed != nullptr && words.ltrim('_').equals_insensitive(_managedPointerSuffix));
    };
    // A trailing underscore can mark a member, or be part of the configured suffix.
    auto const words = name.rtrim('_');
    bool const hasSuffix = matchesSuffix(name) || matchesSuffix(words);
    bool const wrongSuffix = !_managedPointerSuffix.empty() && !words.empty() && hasSuffix != (managed != nullptr);

    if ((prefix == _hungarianPrefixes.end() && !wrongSuffix) || isInstantiatedDeclaration(*decl))
    {
      return;
    }

    if (prefix != _hungarianPrefixes.end())
    {
      diag(decl->getLocation(), "pointer variable '%0' must not use Hungarian notation ('%1' prefix)")
        << name << *prefix;
    }

    if (wrongSuffix && managed != nullptr)
    {
      diag(decl->getLocation(), "managed pointer variable '%0' should end with '%1'") << name << _managedPointerSuffix;
    }
    else if (wrongSuffix)
    {
      diag(decl->getLocation(), "raw pointer variable '%0' must not use the '%1' suffix reserved for managed pointers")
        << name << _managedPointerSuffix;
    }
  }
} // namespace clang::tidy::aobus
