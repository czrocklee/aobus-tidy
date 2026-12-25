// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#include "IncompleteTypeSupport.h"

#include "support/QualifiedNames.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/Support/raw_ostream.h>

#include <array>
#include <string>
#include <vector>

namespace clang::tidy::aobus
{
  namespace
  {
    // Every library rejects others, such as std::optional.
    constexpr auto kElementTemplates = std::array{
      StringRef{"deque"},
      StringRef{"flat_map"},
      StringRef{"flat_multimap"},
      StringRef{"flat_multiset"},
      StringRef{"flat_set"},
      StringRef{"forward_list"},
      StringRef{"future"},
      StringRef{"hive"},
      StringRef{"list"},
      StringRef{"map"},
      StringRef{"mdspan"},
      StringRef{"multimap"},
      StringRef{"multiset"},
      StringRef{"priority_queue"},
      StringRef{"promise"},
      StringRef{"queue"},
      StringRef{"set"},
      StringRef{"shared_future"},
      StringRef{"span"},
      StringRef{"stack"},
      StringRef{"unordered_map"},
      StringRef{"unordered_multimap"},
      StringRef{"unordered_multiset"},
      StringRef{"unordered_set"},
      StringRef{"vector"},
    };

    bool isIncompleteClass(TemplateArgument const& argument, ArrayRef<std::string> classNames)
    {
      auto const* record =
        argument.getKind() == TemplateArgument::Type ? argument.getAsType()->getAsCXXRecordDecl() : nullptr;
      return record != nullptr && !record->hasDefinition() &&
             llvm::any_of(classNames, [&](std::string const& name) { return hasQualifiedName(*record, name); });
    }
  } // namespace

  std::vector<std::string> findIncompleteElements(ASTContext const& context, ArrayRef<std::string> classNames)
  {
    auto found = std::vector<std::string>{};

    for (auto const* space : context.getTranslationUnitDecl()->lookup(&context.Idents.get("std")))
    {
      for (auto const name : kElementTemplates)
      {
        for (auto const* declaration : cast<DeclContext>(space)->lookup(&context.Idents.get(name)))
        {
          auto const* classTemplate = dyn_cast<ClassTemplateDecl>(declaration);

          if (classTemplate == nullptr)
          {
            continue;
          }

          for (auto const* specialization : classTemplate->specializations())
          {
            if (specialization->hasDefinition() &&
                llvm::any_of(specialization->getTemplateArgs().asArray(),
                             [&](TemplateArgument const& argument) { return isIncompleteClass(argument, classNames); }))
            {
              auto stream = llvm::raw_string_ostream{found.emplace_back()};
              specialization->getNameForDiagnostic(stream, context.getPrintingPolicy(), true);
            }
          }
        }
      }
    }

    return found;
  }
} // namespace clang::tidy::aobus
