// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "MemberOrderCheck.h"

#include "analysis/SourceLocations.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclFriend.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/TemplateName.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/Specifiers.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/Support/SaveAndRestore.h>

#include <cstddef>
#include <vector>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    struct Section final
    {
      AccessSpecifier access;
      // Null if the section starts with the class.
      AccessSpecDecl const* label;
      std::vector<Decl const*> members;
    };

    // Finds uses that must follow the declaration. A function body and similar parts are compiled after
    // the class, in order, so they still need the definition of a function that deduces its return type.
    class EarlyUseVisitor final : public RecursiveASTVisitor<EarlyUseVisitor>
    {
    public:
      explicit EarlyUseVisitor(Section const& section)
      {
        for (auto const* member : section.members)
        {
          auto const* friendship = dyn_cast<FriendDecl>(member);
          auto const* function = friendship != nullptr ? friendship->getFriendDecl() : nullptr;
          _members.insert((function != nullptr ? function : member)->getCanonicalDecl());
        }
      }

      bool TraverseStmt(Stmt* statement, DataRecursionQueue* queue = nullptr)
      {
        if (_isDeferred || !_deferred.contains(statement))
        {
          return RecursiveASTVisitor::TraverseStmt(statement, queue);
        }

        // Without the queue, the traversal ends before the flag is reset.
        auto const scope = llvm::SaveAndRestore<bool>{_isDeferred, true};
        return RecursiveASTVisitor::TraverseStmt(statement);
      }

      bool TraverseConstructorInitializer(CXXCtorInitializer* initializer)
      {
        auto const scope = llvm::SaveAndRestore<bool>{_isDeferred, true};
        return RecursiveASTVisitor::TraverseConstructorInitializer(initializer);
      }

      bool VisitFunctionDecl(FunctionDecl* function)
      {
        _deferred.insert(function->getBody());

        for (auto* parameter : function->parameters())
        {
          if (parameter->hasUninstantiatedDefaultArg())
          {
            _deferred.insert(parameter->getUninstantiatedDefaultArg());
          }
          else if (parameter->hasDefaultArg() && !parameter->hasUnparsedDefaultArg())
          {
            _deferred.insert(parameter->getDefaultArg());
          }
        }

        if (auto const* type = function->getType()->getAs<FunctionProtoType>(); type != nullptr)
        {
          _deferred.insert(type->getNoexceptExpr());
        }

        // Unlike noexcept, explicit(...) must resolve names at the declaration.
        return TraverseStmt(ExplicitSpecifier::getFromDecl(function).getExpr());
      }

      bool VisitFieldDecl(FieldDecl* field)
      {
        _deferred.insert(field->getInClassInitializer());
        return true;
      }

      bool VisitTypedefTypeLoc(TypedefTypeLoc type) { return tryVisitUse(type.getDecl()); }
      bool VisitTagTypeLoc(TagTypeLoc type) { return tryVisitUse(type.getDecl()); }
      bool VisitUsingTypeLoc(UsingTypeLoc type) { return tryVisitUse(type.getDecl()); }
      bool VisitDeclRefExpr(DeclRefExpr* expr)
      {
        return tryVisitUse(expr->getDecl()) && tryVisitUse(expr->getFoundDecl());
      }
      bool VisitMemberExpr(MemberExpr* expr)
      {
        return tryVisitUse(expr->getMemberDecl()) && tryVisitUse(expr->getFoundDecl().getDecl());
      }

      // In a template, a call can stay unresolved.
      bool VisitOverloadExpr(OverloadExpr* expr)
      {
        return llvm::all_of(expr->decls(), [this](NamedDecl* found) { return tryVisitUse(found); });
      }

      // RecursiveASTVisitor passes only the underlying template to TraverseTemplateName for a specialization.
      bool VisitTemplateSpecializationTypeLoc(TemplateSpecializationTypeLoc type)
      {
        return tryVisitUse(type.getTypePtr()->getTemplateName().getAsUsingShadowDecl());
      }

      // A template template argument names the template without forming a specialization.
      bool TraverseTemplateName(TemplateName name)
      {
        return tryVisitUse(name.getAsTemplateDecl()) && tryVisitUse(name.getAsUsingShadowDecl()) &&
               RecursiveASTVisitor::TraverseTemplateName(name);
      }

    private:
      static bool isDeduced(FunctionDecl const& function)
      {
        return function.getDeclaredReturnType()->getContainedAutoType() != nullptr;
      }

      static Decl const* functionMember(FunctionDecl const& function)
      {
        auto const* pattern = function.getTemplateInstantiationPattern();
        auto const& written = pattern != nullptr ? *pattern : function;
        Decl const* declaration = written.getDescribedFunctionTemplate();
        return (declaration != nullptr ? declaration : &written)->getCanonicalDecl();
      }

      // The declaration in the class for a specialization, a template pattern or a name from a using-declaration.
      static Decl const* writtenMember(Decl const& declaration)
      {
        if (auto const* function = dyn_cast<FunctionDecl>(&declaration); function != nullptr)
        {
          return functionMember(*function);
        }

        if (auto const* shadow = dyn_cast<UsingShadowDecl>(&declaration); shadow != nullptr)
        {
          return shadow->getIntroducer()->getCanonicalDecl();
        }

        if (auto const* variable = dyn_cast<VarTemplateSpecializationDecl>(&declaration); variable != nullptr)
        {
          return variable->getSpecializedTemplate()->getCanonicalDecl();
        }

        auto const* record = dyn_cast<CXXRecordDecl>(&declaration);
        auto const* pattern = record != nullptr ? record->getDescribedClassTemplate() : nullptr;
        return pattern != nullptr ? pattern->getCanonicalDecl() : declaration.getCanonicalDecl();
      }

      bool tryVisitUse(Decl const* decl)
      {
        if (_isDeferred)
        {
          auto const* function = dyn_cast_or_null<FunctionDecl>(decl);
          _found =
            _found || (function != nullptr && isDeduced(*function) && _members.contains(functionMember(*function)));
          return !_found;
        }

        // An enumerator or a nested type needs the member that contains it.
        while (decl != nullptr && !_found)
        {
          _found = _members.contains(decl->getCanonicalDecl()) || _members.contains(writtenMember(*decl));
          decl = dyn_cast_or_null<Decl>(decl->getDeclContext());
        }

        return !_found;
      }

      llvm::SmallPtrSet<Decl const*, 8> _members;
      llvm::SmallPtrSet<Stmt const*, 16> _deferred;
      bool _isDeferred = false;
      bool _found = false;
    };

    bool hasData(Section const& section)
    {
      return llvm::any_of(section.members, [](Decl const* member) { return isa<FieldDecl>(member); });
    }

    // Whether the class defines a static data member that runs code when the program starts or ends.
    bool hasDynamicStaticData(Section const& section)
    {
      return llvm::any_of(section.members,
                          [](Decl const* member)
                          {
                            auto const* variable = dyn_cast<VarDecl>(member);

                            if (variable == nullptr || !variable->isInline() || variable->isConstexpr())
                            {
                              return false;
                            }

                            auto const* initializer = variable->getInit();
                            return variable->getType()->isDependentType() ||
                                   (initializer != nullptr && initializer->isValueDependent()) ||
                                   !variable->hasConstantInitialization() ||
                                   variable->needsDestruction(variable->getASTContext()) != QualType::DK_none;
                          });
    }

    // Whether the later section compiles in front of the earlier one, with the same initialization order.
    bool canPrecede(Section const& later, Section const& earlier)
    {
      if ((hasData(later) && hasData(earlier)) || (hasDynamicStaticData(later) && hasDynamicStaticData(earlier)))
      {
        return false;
      }

      auto visitor = EarlyUseVisitor{earlier};

      // RecursiveASTVisitor takes mutable nodes; this visitor only inspects them.
      // It stops at the first use.
      return llvm::all_of(later.members,
                          [&visitor](Decl const* member)
                          {
                            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
                            return visitor.TraverseDecl(const_cast<Decl*>(member));
                          });
    }

    std::vector<Section> sections(CXXRecordDecl const& record)
    {
      auto result = std::vector<Section>{};
      auto generated = std::vector<Decl const*>{};
      auto const start = [&](AccessSpecifier access, AccessSpecDecl const* label)
      {
        if (result.empty() || result.back().access != access)
        {
          result.push_back({.access = access, .label = label, .members = {}});
        }
      };

      for (auto const* decl : record.decls())
      {
        // Labels and members that a macro generates cannot move separately.
        bool const isGenerated = decl->getLocation().isMacroID();

        if (auto const* label = dyn_cast<AccessSpecDecl>(decl); label != nullptr)
        {
          if (!isGenerated && label->getLocation().isValid())
          {
            start(label->getAccess(), label);
          }

          continue;
        }

        if (decl->isImplicit() && !isa<FieldDecl>(decl))
        {
          continue;
        }

        // Default private access counts only if a member precedes the first label.
        if (result.empty() && !isGenerated && isa<NamedDecl>(decl))
        {
          start(record.isClass() ? AS_private : AS_public, nullptr);
          result.back().members = generated;
        }

        (result.empty() ? generated : result.back().members).push_back(decl);
      }

      return result;
    }
  } // namespace

  void MemberOrderCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(
      cxxRecordDecl(isDefinition(), unless(isExpansionInSystemHeader()), unless(isImplicit())).bind("record"), this);
  }

  void MemberOrderCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* record = result.Nodes.getNodeAs<CXXRecordDecl>("record");

    if (record == nullptr || isTemplateInstantiation(record->getTemplateSpecializationKind()) ||
        !isUserFileLocation(record->getLocation(), *result.SourceManager))
    {
      return;
    }

    auto const ordered = sections(*record);

    for (std::size_t index = 1; index < ordered.size(); ++index)
    {
      auto const& earlier = ordered[index - 1];
      auto const& later = ordered[index];

      if (later.access < earlier.access && canPrecede(later, earlier))
      {
        diag(later.label->getLocation(),
             "'%0' access section appears after '%1'; "
             "expected public before protected before private")
          << getAccessSpelling(later.access) << getAccessSpelling(earlier.access);
        return;
      }
    }
  }
} // namespace clang::tidy::aobus
