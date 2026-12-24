// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "StrictForwardDeclarationCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/FileEntry.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/StringSwitch.h>

#include <cstddef>
#include <cstdint>
#include <vector>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    struct Specialization final
    {
      TemplateDecl const* declaration = nullptr;
      llvm::ArrayRef<TemplateArgument> arguments;
    };

    Specialization getSpecialization(QualType type)
    {
      type = type.getCanonicalType();

      if (auto const* specialization = type->getAs<TemplateSpecializationType>(); specialization != nullptr)
      {
        return {
          .declaration = specialization->getTemplateName().getAsTemplateDecl(),
          .arguments = specialization->template_arguments(),
        };
      }

      if (auto const* record = type->getAs<RecordType>(); record != nullptr)
      {
        if (auto const* specialization = dyn_cast<ClassTemplateSpecializationDecl>(record->getDecl());
            specialization != nullptr)
        {
          return {
            .declaration = specialization->getSpecializedTemplate(),
            .arguments = specialization->getTemplateArgs().asArray(),
          };
        }
      }

      return {};
    }

    // Visit element slots, not policies such as a map allocator that may
    // repeat both element types inside another specialization.
    std::size_t valueArgumentCount(Specialization const& specialization)
    {
      auto const* decl = specialization.declaration;

      if (decl == nullptr || !decl->isInStdNamespace())
      {
        return 0;
      }

      return llvm::StringSwitch<std::size_t>{decl->getName()}
        .Cases({"optional", "array", "vector", "deque", "list", "forward_list"}, 1)
        .Cases({"set", "multiset", "unordered_set", "unordered_multiset"}, 1)
        .Cases({"pair", "expected", "map", "multimap", "unordered_map", "unordered_multimap"}, 2)
        .Cases({"tuple", "variant"}, specialization.arguments.size())
        .Default(0);
    }

    struct WeakRef final
    {
      DeclaratorDecl const* declaration;
      QualType type;
    };

    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    struct FwdDeclVisitor : public RecursiveASTVisitor<FwdDeclVisitor>
    {
      llvm::ArrayRef<StringRef> customSmartPointerNames;
      llvm::DenseSet<CXXRecordDecl const*> strongRefs;
      llvm::DenseSet<FileID> strongFileIDs;
      std::vector<WeakRef> weakRefs;
      llvm::SmallPtrSet<Type const*, 8> valueArguments;
      llvm::SmallPtrSet<Type const*, 8> opaqueArguments;
      SourceManager* sm{};

      bool isSmartPointer(TemplateDecl const* decl, bool includeWeak) const
      {
        if (decl == nullptr)
        {
          return false;
        }

        if (auto const name = decl->getName();
            decl->isInStdNamespace() &&
            (name == "unique_ptr" || name == "shared_ptr" || (includeWeak && name == "weak_ptr")))
        {
          return true;
        }

        if (customSmartPointerNames.empty())
        {
          return false;
        }

        auto const qualifiedName = decl->getQualifiedNameAsString();
        return llvm::any_of(customSmartPointerNames,
                            [&](StringRef pointer)
                            {
                              if (!pointer.contains("::"))
                              {
                                return pointer == decl->getName();
                              }

                              pointer.consume_front("::");
                              return pointer == qualifiedName;
                            });
      }

      CXXRecordDecl const* getRecordDeclFromType(QualType qt) const
      {
        if (qt.isNull())
        {
          return nullptr;
        }

        auto pointee = qt.getNonReferenceType();

        if (auto const* pt = pointee->getAs<PointerType>(); pt != nullptr)
        {
          pointee = pt->getPointeeType();
        }

        auto const* record = pointee->getAs<RecordType>();

        if (record == nullptr && pointee->getAs<TemplateSpecializationType>() == nullptr)
        {
          return nullptr;
        }

        if (auto const specialization = getSpecialization(pointee); isSmartPointer(specialization.declaration, true))
        {
          // Only the first type is the pointee, even if it is scalar and a later deleter is a class.
          for (auto const& argument : specialization.arguments)
          {
            if (argument.getKind() == TemplateArgument::Type)
            {
              return getRecordDeclFromType(argument.getAsType());
            }
          }

          return nullptr;
        }

        auto const* crd = record != nullptr ? dyn_cast<CXXRecordDecl>(record->getDecl()) : nullptr;
        return crd != nullptr ? crd->getCanonicalDecl() : nullptr;
      }

      static bool isHeaderName(StringRef name) { return name.ends_with(".h") || name.ends_with(".hpp"); }

      // A diagnostic needs both a header spelling and a main-file expansion. A
      // plain implementation file can only supply that combination through a
      // macro. Check source provenance, not the shapes seen by MatchFinder: it
      // can skip a system declaration that encloses user-written parameters.
      static bool canHaveWeakRefs(SourceManager const& sm)
      {
        // The native clang-tidy frontend can install an idle ASTReader. Actual
        // serialized inputs reserve source-location entries before the TU match.
        if (sm.loaded_sloc_entry_size() != 0 ||
            isHeaderName(sm.getFilename(sm.getLocForStartOfFile(sm.getMainFileID()))))
        {
          return true;
        }

        bool sawMainExpansion = false;

        for (std::uint32_t i = 1; i < sm.local_sloc_entry_size(); ++i)
        {
          if (auto const& entry = sm.getLocalSLocEntry(i); entry.isFile())
          {
            // isInMainFile can also accept a detached file with no includer.
            auto const& file = entry.getFile();

            if (auto const& original = file.getContentCache().OrigEntry;
                file.getIncludeLoc().isInvalid() && original && isHeaderName(original->getName()))
            {
              return true;
            }
          }
          else
          {
            // A nested expansion references an already allocated outer entry, but
            // its spelling (including a substituted argument) can come from another file.
            auto const& expansion = entry.getExpansion();

            if (auto const start = expansion.getExpansionLocStart(); start.isInvalid() ||
                                                                     (start.isMacroID() && !sawMainExpansion) ||
                                                                     !sm.isInMainFile(sm.getExpansionLoc(start)))
            {
              continue;
            }

            sawMainExpansion = true;
            auto const spelling = sm.getSpellingLoc(expansion.getSpellingLoc());

            if (isHeaderName(sm.getFilename(spelling)))
            {
              // Line markers can change system-header status within the spelling file.
              auto const& file = sm.getSLocEntry(sm.getFileID(spelling)).getFile();

              if (file.hasLineDirectives() || !SrcMgr::isSystem(file.getFileCharacteristic()))
              {
                return true;
              }
            }
          }
        }

        return false;
      }

      bool isHeader(SourceLocation loc) const
      {
        if (loc.isInvalid())
        {
          return false;
        }

        SourceLocation const spellLoc = sm->getSpellingLoc(loc);

        if (sm->isInSystemHeader(spellLoc))
        {
          return false;
        }

        return isHeaderName(sm->getFilename(spellLoc));
      }

      void recordStrongFileID(SourceLocation loc)
      {
        if (loc.isInvalid())
        {
          return;
        }

        if (SourceLocation const spellLoc = sm->getSpellingLoc(loc); sm->isInSystemHeader(spellLoc))
        {
          return;
        }

        strongFileIDs.insert(sm->getFileID(sm->getExpansionLoc(loc)));
      }

      void recordArgument(TemplateArgument const& argument, FieldDecl const* field, bool byValue)
      {
        if (argument.getKind() == TemplateArgument::Pack)
        {
          for (auto const& element : argument.pack_elements())
          {
            recordArgument(element, field, byValue);
          }
        }
        else if (argument.getKind() == TemplateArgument::Type)
        {
          auto const type = argument.getAsType();

          if (type->isPointerType() || type->isReferenceType())
          {
            return;
          }

          // Nested aliases can duplicate a whole subtree. A later value use
          // still matters if the first occurrence was in an opaque wrapper.
          if (auto& visited = byValue ? valueArguments : opaqueArguments;
              field == nullptr || visited.insert(type.getCanonicalType().getTypePtr()).second)
          {
            recordTypeUse(type, field, byValue);
          }
        }
      }

      void recordTypeUse(QualType type, FieldDecl const* field = nullptr, bool byValue = true)
      {
        auto const specialization = getSpecialization(type);

        if (auto const* decl = specialization.declaration; field != nullptr && isSmartPointer(decl, false))
        {
          // Only the pointee is weak. The wrapper and a unique_ptr's stored
          // deleter can independently require the same provider.
          if (auto const* wrapper = type->getAsCXXRecordDecl(); wrapper != nullptr)
          {
            strongRefs.insert(wrapper->getCanonicalDecl());
          }

          if (decl->isInStdNamespace() && decl->getName() == "unique_ptr" && specialization.arguments.size() > 1)
          {
            recordArgument(specialization.arguments[1], nullptr, true);
          }

          recordWeakRef(field, type);
          return;
        }

        if (byValue)
        {
          if (auto const* crd = getRecordDeclFromType(type); crd != nullptr)
          {
            strongRefs.insert(crd);
          }
          else if (auto const* et = type->getAs<EnumType>(); et != nullptr)
          {
            recordStrongFileID(et->getDecl()->getLocation());
          }
        }

        if (auto const count = valueArgumentCount(specialization); count != 0)
        {
          for (auto const& argument : specialization.arguments.take_front(count))
          {
            recordArgument(argument, field, byValue);
          }
        }
        else if (field != nullptr)
        {
          // A third-party template can also wrap managed pointers, but its
          // other arguments need not be stored by value.
          for (auto const& argument : specialization.arguments)
          {
            recordArgument(argument, field, false);
          }
        }
      }

      bool shouldVisitTemplateInstantiations() const { return false; }

      void recordTypeAliasDependency(SourceLocation useLoc, SourceLocation declLoc)
      {
        // Alias names cannot be forward-declared. Only uses in the selected file
        // require their provider; a provider's own alias use must not retain it.
        if (useLoc.isValid() && sm->isInMainFile(sm->getExpansionLoc(useLoc)))
        {
          recordStrongFileID(declLoc);
        }
      }

      bool VisitTypedefTypeLoc(TypedefTypeLoc typeLoc)
      {
        recordTypeAliasDependency(typeLoc.getBeginLoc(), typeLoc.getTypePtr()->getDecl()->getLocation());
        return true;
      }

      bool VisitTemplateSpecializationTypeLoc(TemplateSpecializationTypeLoc typeLoc)
      {
        if (auto const* alias =
              dyn_cast_or_null<TypeAliasTemplateDecl>(typeLoc.getTypePtr()->getTemplateName().getAsTemplateDecl());
            alias != nullptr)
        {
          recordTypeAliasDependency(typeLoc.getBeginLoc(), alias->getLocation());
        }

        return true;
      }

      void recordWeakRef(DeclaratorDecl const* decl, QualType type)
      {
        if (sm->isInMainFile(sm->getExpansionLoc(decl->getLocation())))
        {
          weakRefs.push_back({.declaration = decl, .type = type});
        }
      }

      bool VisitFieldDecl(FieldDecl* decl)
      {
        if (!isHeader(decl->getLocation()))
        {
          return true;
        }

        if (auto const qt = decl->getType(); qt->isPointerType() || qt->isReferenceType())
        {
          recordWeakRef(decl, qt);
        }
        else
        {
          valueArguments.clear();
          opaqueArguments.clear();
          recordTypeUse(qt, decl);
        }

        return true;
      }

      bool VisitParmVarDecl(ParmVarDecl* decl)
      {
        if (!isHeader(decl->getLocation()))
        {
          return true;
        }

        if (QualType const qt = decl->getType(); qt->isPointerType() || qt->isReferenceType())
        {
          recordWeakRef(decl, qt);
        }
        else
        {
          recordTypeUse(qt);
        }

        return true;
      }

      bool VisitFunctionDecl(FunctionDecl* decl)
      {
        if (!isHeader(decl->getLocation()))
        {
          return true;
        }

        if (QualType const qt = decl->getReturnType(); !qt->isPointerType() && !qt->isReferenceType())
        {
          recordTypeUse(qt);
        }

        return true;
      }

      bool VisitCXXRecordDecl(CXXRecordDecl* decl)
      {
        if (decl->hasDefinition())
        {
          for (auto const& base : decl->bases())
          {
            if (auto const* crd = getRecordDeclFromType(base.getType()); crd != nullptr)
            {
              strongRefs.insert(crd);
            }
          }
        }

        return true;
      }

      void recordMemberOwner(RecordDecl const* owner)
      {
        if (auto const* record = dyn_cast_or_null<CXXRecordDecl>(owner); record != nullptr)
        {
          strongRefs.insert(record->getCanonicalDecl());
        }
      }

      bool VisitMemberExpr(MemberExpr* expr)
      {
        if (auto const* method = dyn_cast<CXXMethodDecl>(expr->getMemberDecl()); method != nullptr)
        {
          recordMemberOwner(method->getParent());
        }
        else if (auto const* field = dyn_cast<FieldDecl>(expr->getMemberDecl()); field != nullptr)
        {
          recordMemberOwner(field->getParent());
        }

        return true;
      }

      bool VisitDeclRefExpr(DeclRefExpr* expr)
      {
        if (auto const* method = dyn_cast<CXXMethodDecl>(expr->getDecl()); method != nullptr)
        {
          recordMemberOwner(method->getParent());
        }

        // An opaque enum declaration names the type but not its enumerators.
        if (auto const* ecd = dyn_cast<EnumConstantDecl>(expr->getDecl()); ecd != nullptr)
        {
          if (auto const* ed = dyn_cast<EnumDecl>(ecd->getDeclContext()); ed != nullptr)
          {
            recordStrongFileID(ed->getLocation());
          }
        }

        return true;
      }

      bool VisitCXXConstructExpr(CXXConstructExpr* expr)
      {
        if (auto const* ctor = expr->getConstructor(); ctor != nullptr)
        {
          recordMemberOwner(ctor->getParent());
        }

        return true;
      }

      bool VisitCXXDeleteExpr(CXXDeleteExpr* expr)
      {
        if (auto const* crd = getRecordDeclFromType(expr->getDestroyedType()); crd != nullptr)
        {
          strongRefs.insert(crd);
        }

        return true;
      }

      void populateStrongFileIDs()
      {
        for (auto const* strongCrd : strongRefs)
        {
          for (auto const* redecl : strongCrd->redecls())
          {
            if (redecl->getLocation().isValid() && redecl->isThisDeclarationADefinition())
            {
              strongFileIDs.insert(sm->getFileID(sm->getExpansionLoc(redecl->getLocation())));
            }
          }
        }
      }

      bool hasLocalDeclarationOrRequiredHeader(CXXRecordDecl const* record, FileID refFile) const
      {
        auto definitionFile = FileID{};

        for (auto const* redecl : record->redecls())
        {
          if (redecl->getLocation().isInvalid())
          {
            continue;
          }

          auto const file = sm->getFileID(sm->getExpansionLoc(redecl->getLocation()));

          if (file == refFile)
          {
            return true;
          }

          if (redecl->isThisDeclarationADefinition())
          {
            definitionFile = file;
          }
        }

        return definitionFile.isValid() && strongFileIDs.contains(definitionFile);
      }

      void processWeakRef(WeakRef const& ref, StrictForwardDeclarationCheck* checker) const
      {
        auto const* weak = ref.declaration;
        auto const qt = ref.type;

        if (qt.isNull())
        {
          return;
        }

        auto pointee = qt.getNonReferenceType();

        if (pointee->isPointerType())
        {
          pointee = pointee->getPointeeType();
        }

        if (pointee->getAs<TypedefType>() != nullptr)
        {
          return;
        }

        auto const* record = getRecordDeclFromType(qt);

        if (record == nullptr || strongRefs.contains(record))
        {
          return;
        }

        if (record->getLocation().isValid() && sm->isInSystemHeader(record->getLocation()))
        {
          return;
        }

        if (auto const refFile = sm->getFileID(sm->getExpansionLoc(weak->getLocation()));
            !hasLocalDeclarationOrRequiredHeader(record, refFile))
        {
          checker->diag(weak->getLocation(), "use forward declaration instead of including the header for %1 '%0'")
            << record->getNameAsString() << record->getKindName();
        }
      }
    };
  } // namespace

  StrictForwardDeclarationCheck::StrictForwardDeclarationCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _customSmartPointerNames{utils::options::parseStringList(Options.get("CustomSmartPointerNames", ""))}
  {
  }

  void StrictForwardDeclarationCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "CustomSmartPointerNames", utils::options::serializeStringList(_customSmartPointerNames));
  }

  void StrictForwardDeclarationCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(translationUnitDecl(), this);
  }

  void StrictForwardDeclarationCheck::check(MatchFinder::MatchResult const& result)
  {
    if (!FwdDeclVisitor::canHaveWeakRefs(*result.SourceManager))
    {
      return;
    }

    auto visitor = FwdDeclVisitor{};
    visitor.sm = result.SourceManager;
    visitor.customSmartPointerNames = _customSmartPointerNames;
    visitor.TraverseAST(*result.Context);

    if (visitor.weakRefs.empty())
    {
      return;
    }

    visitor.populateStrongFileIDs();

    for (auto const& weak : visitor.weakRefs)
    {
      visitor.processWeakRef(weak, this);
    }
  }
} // namespace clang::tidy::aobus
