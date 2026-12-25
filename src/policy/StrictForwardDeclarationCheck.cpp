// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "StrictForwardDeclarationCheck.h"

#include "policy/IncompleteTypeSupport.h"
#include "support/QualifiedNames.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTConcept.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclFriend.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/NestedNameSpecifierBase.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/PrettyPrinter.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/StmtCXX.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Builtins.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/FileEntry.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/Lambda.h>
#include <clang/Basic/OperatorKinds.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Lex/MacroArgs.h>
#include <clang/Lex/MacroInfo.h>
#include <clang/Lex/PPCallbacks.h>
#include <clang/Lex/Preprocessor.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/MapVector.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLForwardCompat.h>
#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/StringSwitch.h>
#include <llvm/Support/SaveAndRestore.h>
#include <llvm/Support/raw_ostream.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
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

    CXXRecordDecl const* recordOf(QualType type)
    {
      auto const* record = type.getCanonicalType()->getAs<RecordType>();
      return record != nullptr ? dyn_cast<CXXRecordDecl>(record->getDecl()) : nullptr;
    }

    void forEachType(ArrayRef<TemplateArgument> arguments, llvm::function_ref<void(QualType)> function)
    {
      for (auto const& argument : arguments)
      {
        if (argument.getKind() == TemplateArgument::Pack)
        {
          forEachType(argument.pack_elements(), function);
        }
        else if (argument.getKind() == TemplateArgument::Type)
        {
          function(argument.getAsType());
        }
      }
    }

    struct WeakRef final
    {
      DeclaratorDecl const* declaration;
      CXXRecordDecl const* record;
    };

    // A header stays if the main file depends on more than the names of the classes that this check reports. Each
    // mention of a class counts as such a dependency unless its position is known to accept an incomplete type.
    //
    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    struct FwdDeclVisitor : public RecursiveASTVisitor<FwdDeclVisitor>
    {
      using Base = RecursiveASTVisitor<FwdDeclVisitor>;

      struct Directive final
      {
        FileID file;
        NamespaceDecl const* nominated;
      };

      llvm::ArrayRef<StringRef> customSmartPointerNames;
      llvm::DenseSet<CXXRecordDecl const*> strongRefs;
      llvm::DenseSet<FileID> strongFileIDs;
      std::vector<WeakRef> weakRefs;
      // The files that declare each class or namespace that the main file names but does not declare.
      llvm::MapVector<Decl const*, llvm::SmallVector<FileID, 1>> providers;
      std::vector<Directive> directives;
      SourceManager* sm{};

      // The innermost function whose body is being traversed.
      FunctionDecl const* function = nullptr;
      // Whether an enclosing type already covers this one.
      bool isInsideType = false;
      // Expressions that only bind or discard an object.
      llvm::SmallPtrSet<Expr const*, 16> bindings;

      enum class Wrapper : std::uint8_t
      {
        None,
        // Remembers how to destroy the object.
        Shared,
        // Destroys the object where its own destructor is instantiated.
        Owning,
      };

      Wrapper wrapperKind(TemplateDecl const* decl) const
      {
        if (decl == nullptr)
        {
          return Wrapper::None;
        }

        if (decl->isInStdNamespace())
        {
          if (auto const kind = llvm::StringSwitch<Wrapper>{decl->getName()}
                                  .Cases({"shared_ptr", "weak_ptr"}, Wrapper::Shared)
                                  .Case("unique_ptr", Wrapper::Owning)
                                  .Default(Wrapper::None);
              kind != Wrapper::None)
          {
            return kind;
          }
        }

        return llvm::any_of(customSmartPointerNames,
                            [&](StringRef pointer)
                            {
                              return pointer.contains("::")
                                       ? hasQualifiedName(*decl, pointer)
                                       : decl->getDeclName().isIdentifier() && pointer == decl->getName();
                            })
                 ? Wrapper::Owning
                 : Wrapper::None;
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

      bool isMainFileUse(SourceLocation loc) const
      {
        return loc.isValid() && sm->isInMainFile(sm->getExpansionLoc(loc));
      }

      bool isMainHeaderUse(SourceLocation loc) const
      {
        if (!isMainFileUse(loc))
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

      // A forward declaration of a template would repeat its parameters, and it cannot repeat default arguments.
      void recordTemplate(TemplateDecl const* decl)
      {
        if (decl != nullptr)
        {
          recordStrongFileID(decl->getLocation());

          if (auto const* classTemplate = dyn_cast<ClassTemplateDecl>(decl); classTemplate != nullptr)
          {
            recordStrongRef(classTemplate->getTemplatedDecl());
          }
        }
      }

      void recordStrongRef(RecordDecl const* owner)
      {
        if (auto const* record = dyn_cast_or_null<CXXRecordDecl>(owner); record != nullptr)
        {
          strongRefs.insert(record->getCanonicalDecl());
        }
      }

      // Even a pointer to an incomplete class can change what a template or a trait does.
      void recordEveryClass(QualType type)
      {
        type = type.getCanonicalType();

        if (auto const* array = type->getAsArrayTypeUnsafe(); array != nullptr)
        {
          recordEveryClass(array->getElementType());
        }
        else if (auto const* member = type->getAs<MemberPointerType>(); member != nullptr)
        {
          recordStrongRef(member->getMostRecentCXXRecordDecl());
          recordEveryClass(member->getPointeeType());
        }
        else if (auto const pointee = type->getPointeeType(); !pointee.isNull())
        {
          recordEveryClass(pointee);
        }
        else if (auto const* prototype = type->getAs<FunctionProtoType>(); prototype != nullptr)
        {
          recordEveryClass(prototype->getReturnType());
          llvm::for_each(prototype->param_types(), [this](QualType parameter) { recordEveryClass(parameter); });
        }
        else
        {
          recordStrongRef(recordOf(type));
          forEachType(getSpecialization(type).arguments, [this](QualType argument) { recordEveryClass(argument); });
        }
      }

      // Code that this check does not examine can also destroy objects of the type.
      void recordEveryUse(QualType type)
      {
        recordEveryClass(type);
        type = type.getNonReferenceType();
        recordOwnedClasses(type->isPointerType() ? type->getPointeeType() : type);
      }

      static bool isDefaultDelete(QualType type)
      {
        auto const* record = recordOf(type);
        return record != nullptr && record->isInStdNamespace() && record->getName() == "default_delete";
      }

      // A container of pointers to the specialization, for example, does not instantiate it.
      static bool canUseArgumentsByValue(CXXRecordDecl const& record)
      {
        auto const* specialization = dyn_cast<ClassTemplateSpecializationDecl>(&record);
        auto const* pattern = specialization != nullptr
                                ? specialization->getSpecializedTemplate()->getTemplatedDecl()->getDefinition()
                                : nullptr;
        return pattern == nullptr || pattern->hasAnyDependentBases() ||
               llvm::any_of(pattern->decls(),
                            [](Decl const* member)
                            {
                              auto const* field = dyn_cast<FieldDecl>(member);
                              return isa<StaticAssertDecl>(member) ||
                                     (field != nullptr && field->getType()->isDependentType() &&
                                      field->getType()->getPointeeType().isNull());
                            });
      }

      // Whether instantiating this third-party specialization as a value can depend on the class.
      bool hasInLayout(QualType type, CXXRecordDecl const& record, llvm::SmallPtrSetImpl<Type const*>& visited) const
      {
        auto const* element = type.getCanonicalType()->getBaseElementTypeUnsafe();
        auto const* owner = element->getAsCXXRecordDecl();

        if (owner == nullptr || !visited.insert(element).second)
        {
          return false;
        }

        if (declaresSameEntity(owner, &record))
        {
          return true;
        }

        auto const specialization = getSpecialization(QualType{element, 0});

        if (wrapperKind(specialization.declaration) != Wrapper::None)
        {
          return false;
        }

        // The standard containers have indirect layouts but still require a complete type.
        if (owner->isInStdNamespace())
        {
          bool hasRecord = false;
          forEachType(
            specialization.arguments, [&](QualType argument) { hasRecord |= hasInLayout(argument, record, visited); });
          return hasRecord;
        }

        auto const* definition = owner->getDefinition();

        if (definition == nullptr)
        {
          return canUseArgumentsByValue(*owner);
        }

        return llvm::any_of(definition->bases(),
                            [&](CXXBaseSpecifier const& base)
                            { return hasInLayout(base.getType(), record, visited); }) ||
               llvm::any_of(definition->decls(),
                            [&](Decl const* member)
                            {
                              auto const* field = dyn_cast<FieldDecl>(member);
                              return isa<StaticAssertDecl>(member) ||
                                     (field != nullptr && hasInLayout(field->getType(), record, visited));
                            });
      }

      // Calls the function with each class that this type names only through a pointer, reference or smart pointer.
      // Records the others if the type is a value.
      void visitType(QualType type, bool isValue, llvm::function_ref<void(CXXRecordDecl const*)> recordWeak)
      {
        type = type.getCanonicalType();

        if (auto const* expansion = type->getAs<PackExpansionType>(); expansion != nullptr)
        {
          visitType(expansion->getPattern(), isValue, recordWeak);
        }
        else if (auto const* array = type->getAsArrayTypeUnsafe(); array != nullptr)
        {
          visitType(array->getElementType(), true, recordWeak);
        }
        else if (type->isMemberPointerType())
        {
          // In the Microsoft ABI, the definition determines the size.
          recordEveryClass(type);
        }
        else if (auto const pointee = type->getPointeeType(); !pointee.isNull())
        {
          recordWeak(recordOf(pointee));
          visitType(pointee, false, recordWeak);
        }
        else if (auto const* prototype = type->getAs<FunctionProtoType>(); prototype != nullptr)
        {
          visitType(prototype->getReturnType(), isValue, recordWeak);
          llvm::for_each(
            prototype->param_types(), [&](QualType parameter) { visitType(parameter, isValue, recordWeak); });
        }
        else if (auto const* enumeration = type->getAsEnumDecl(); enumeration != nullptr)
        {
          recordStrongFileID(enumeration->getLocation());
        }
        else if (auto const specialization = getSpecialization(type); specialization.declaration != nullptr)
        {
          visitSpecialization(type, specialization, isValue, recordWeak);
        }
        else if (isValue)
        {
          recordStrongRef(recordOf(type));
        }
      }

      void visitSpecialization(QualType type,
                               Specialization const& specialization,
                               bool isValue,
                               llvm::function_ref<void(CXXRecordDecl const*)> recordWeak)
      {
        auto const* decl = specialization.declaration;

        if (isValue)
        {
          recordStrongRef(recordOf(type));
        }

        recordSpecialization(type);

        if (wrapperKind(decl) != Wrapper::None)
        {
          // Only the first type is the pointee, even if it is scalar and a later deleter is a class.
          bool isPointee = true;
          forEachType(specialization.arguments,
                      [&](QualType argument)
                      {
                        // A weak_ptr only observes an object that a shared_ptr manages.
                        if (isPointee && !(decl->isInStdNamespace() && decl->getName() == "weak_ptr"))
                        {
                          recordWeak(recordOf(argument));
                        }

                        // The default deleter needs the definition only where it deletes an object.
                        visitType(argument, isValue && !isPointee && !isDefaultDelete(argument), recordWeak);
                        isPointee = false;
                      });
          return;
        }

        bool const isOpaque = !decl->isInStdNamespace() && !type->isDependentType();

        if (isValue && isOpaque &&
            !acceptsIncompleteInstantiation(
              type, [this](TemplateDecl const& declaration) { return wrapperKind(&declaration) != Wrapper::None; }))
        {
          recordEveryClass(type);
          return;
        }

        forEachType(specialization.arguments,
                    [&](QualType argument)
                    {
                      auto visited = llvm::SmallPtrSet<Type const*, 8>{};
                      auto const* record = argument->getBaseElementTypeUnsafe()->getAsCXXRecordDecl();
                      visitType(argument,
                                isValue && (!isOpaque || (record != nullptr && hasInLayout(type, *record, visited))),
                                recordWeak);
                    });
      }

      // The header of the template does not have to supply its specializations.
      void recordSpecialization(QualType type)
      {
        auto const* record = dyn_cast_or_null<ClassTemplateSpecializationDecl>(recordOf(type));

        if (record == nullptr)
        {
          return;
        }

        if (record->isExplicitSpecialization())
        {
          recordStrongFileID(record->getLocation());
        }
        else if (auto const* partial =
                   record->getSpecializedTemplateOrPartial().dyn_cast<ClassTemplatePartialSpecializationDecl*>();
                 partial != nullptr)
        {
          recordStrongFileID(partial->getLocation());
        }
      }

      void visitWrittenType(QualType type)
      {
        visitType(type, true, [](CXXRecordDecl const*) {});
      }

      // Whether creating, copying or destroying an object can run code of the class template.
      static bool hasMemberCode(CXXRecordDecl const& pattern)
      {
        return pattern.hasInClassInitializer() ||
               llvm::any_of(pattern.methods(),
                            [](CXXMethodDecl const* method)
                            {
                              return method->isUserProvided() &&
                                     (isa<CXXConstructorDecl, CXXDestructorDecl>(method) ||
                                      method->isCopyAssignmentOperator() || method->isMoveAssignmentOperator());
                            });
      }

      // Classes that the destructor of this type destroys through a smart pointer.
      void recordOwnedClasses(QualType type, llvm::SmallPtrSetImpl<Type const*>& visited)
      {
        auto const* element = type.getCanonicalType()->getBaseElementTypeUnsafe();

        if (!element->isRecordType() || !visited.insert(element).second)
        {
          return;
        }

        auto const specialization = getSpecialization(QualType{element, 0});

        if (auto const kind = wrapperKind(specialization.declaration); kind != Wrapper::None)
        {
          if (kind == Wrapper::Owning)
          {
            forEachType(specialization.arguments, [this](QualType argument) { recordEveryClass(argument); });
          }

          return;
        }

        auto const* definition = element->getAsCXXRecordDecl()->getDefinition();

        if (definition == nullptr || definition->isInStdNamespace())
        {
          forEachType(specialization.arguments, [&](QualType argument) { recordOwnedClasses(argument, visited); });
          return;
        }

        if (auto const* pattern = definition->getTemplateInstantiationPattern();
            pattern != nullptr && hasMemberCode(*pattern))
        {
          recordEveryClass(QualType{element, 0});
        }

        for (auto const& base : definition->bases())
        {
          recordOwnedClasses(base.getType(), visited);
        }

        for (auto const* field : definition->fields())
        {
          recordOwnedClasses(field->getType(), visited);
        }
      }

      void recordOwnedClasses(QualType type)
      {
        auto visited = llvm::SmallPtrSet<Type const*, 8>{};
        recordOwnedClasses(type, visited);
      }

      bool shouldVisitTemplateInstantiations() const { return false; }

      void recordDeclarationDependency(SourceLocation useLoc, SourceLocation declLoc)
      {
        // A provider's own uses of its declarations do not retain the include.
        if (isMainFileUse(useLoc))
        {
          recordStrongFileID(declLoc);
        }
      }

      void recordDirective(UsingDirectiveDecl const& directive)
      {
        directives.push_back({
          .file = sm->getFileID(sm->getExpansionLoc(directive.getLocation())),
          .nominated = directive.getNominatedNamespace(),
        });
      }

      bool TraverseDecl(Decl* decl)
      {
        if (decl == nullptr)
        {
          return true;
        }

        if (auto const* directive = dyn_cast<UsingDirectiveDecl>(decl); directive != nullptr)
        {
          recordDirective(*directive);
          recordMention(*directive->getNominatedNamespace(), directive->getLocation());
        }

        // Another file cannot use a declaration on behalf of the main file.
        if (!isa<TranslationUnitDecl>(decl) && decl->getLexicalDeclContext()->isFileContext())
        {
          auto const begin = sm->getExpansionLoc(decl->getBeginLoc());

          if (auto const file = sm->getFileID(begin); begin.isValid() && !sm->isInMainFile(begin) &&
                                                      file == sm->getFileID(sm->getExpansionLoc(decl->getEndLoc())))
          {
            if (auto const* space = dyn_cast<NamespaceDecl>(decl); space != nullptr)
            {
              llvm::for_each(space->using_directives(),
                             [this](UsingDirectiveDecl const* directive) { recordDirective(*directive); });
            }

            return true;
          }
        }

        auto const* definition = dyn_cast<FunctionDecl>(decl);
        auto const functionScope = llvm::SaveAndRestore{function, definition != nullptr ? definition : function};
        return Base::TraverseDecl(decl);
      }

      void recordMention(NamedDecl const& declaration, SourceLocation loc)
      {
        if (!isMainFileUse(loc) || providers.contains(declaration.getCanonicalDecl()))
        {
          return;
        }

        auto files = llvm::SmallVector<FileID, 1>{};

        for (auto const* redecl : declaration.redecls())
        {
          if (auto const location = redecl->getLocation(); !isMainFileUse(location))
          {
            files.push_back(sm->getFileID(sm->getExpansionLoc(location)));
          }
          else if (location == loc || sm->isBeforeInTranslationUnit(location, loc))
          {
            return;
          }
        }

        if (!files.empty())
        {
          providers.insert({declaration.getCanonicalDecl(), std::move(files)});
        }
      }

      bool TraverseFriendDecl(FriendDecl* decl)
      {
        // 'friend class X;' itself declares X.
        auto const typeScope =
          llvm::SaveAndRestore<bool>{isInsideType, isInsideType || decl->getFriendType() != nullptr};
        return Base::TraverseFriendDecl(decl);
      }

      bool TraverseStmt(Stmt* statement, DataRecursionQueue* queue = nullptr)
      {
        if (queue != nullptr)
        {
          return Base::TraverseStmt(statement, queue);
        }

        auto const typeScope = llvm::SaveAndRestore<bool>{isInsideType, false};
        return Base::TraverseStmt(statement);
      }

      bool TraverseLambdaExpr(LambdaExpr* expr, DataRecursionQueue* queue = nullptr)
      {
        auto const functionScope = llvm::SaveAndRestore<FunctionDecl const*>{function, expr->getCallOperator()};
        return Base::TraverseLambdaExpr(expr, queue);
      }

      bool TraverseLambdaCapture(LambdaExpr* expr, LambdaCapture const* capture, Expr* init)
      {
        if (capture->getCaptureKind() == LCK_ByRef)
        {
          allowBinding(init);
        }

        return Base::TraverseLambdaCapture(expr, capture, init);
      }

      bool TraverseConstructorInitializer(CXXCtorInitializer* init)
      {
        if (auto const* member = init->getAnyMember(); member != nullptr && member->getType()->isReferenceType())
        {
          allowBinding(init->getInit());
        }

        return Base::TraverseConstructorInitializer(init);
      }

      bool TraverseTypeLoc(TypeLoc typeLoc, bool traverseQualifier = true)
      {
        if (typeLoc.isNull())
        {
          return true;
        }

        if (!isInsideType && isMainFileUse(typeLoc.getBeginLoc()))
        {
          visitWrittenType(typeLoc.getType());
        }

        auto const typeScope = llvm::SaveAndRestore<bool>{isInsideType, true};
        return Base::TraverseTypeLoc(typeLoc, traverseQualifier);
      }

      bool TraverseNestedNameSpecifierLoc(NestedNameSpecifierLoc qualifier)
      {
        if (qualifier && isMainFileUse(qualifier.getBeginLoc()))
        {
          if (auto const specifier = qualifier.getNestedNameSpecifier();
              specifier.getKind() == NestedNameSpecifier::Kind::Type)
          {
            recordEveryClass(QualType{specifier.getAsType(), 0});
          }
          else if (specifier.getKind() == NestedNameSpecifier::Kind::Namespace)
          {
            if (auto const* alias = dyn_cast<NamespaceAliasDecl>(specifier.getAsNamespaceAndPrefix().Namespace);
                alias != nullptr)
            {
              recordStrongFileID(alias->getLocation());
            }
          }
        }

        return Base::TraverseNestedNameSpecifierLoc(qualifier);
      }

      // The arguments of a type belong to that type. The others select a function, a variable or a concept.
      bool TraverseTemplateArgumentLoc(TemplateArgumentLoc const& argument)
      {
        if (isMainFileUse(argument.getLocation()))
        {
          if (auto const kind = argument.getArgument().getKind(); kind == TemplateArgument::Type && !isInsideType)
          {
            recordEveryUse(argument.getArgument().getAsType());
          }
          else if (kind == TemplateArgument::Template || kind == TemplateArgument::TemplateExpansion)
          {
            recordTemplate(argument.getArgument().getAsTemplateOrTemplatePattern().getAsTemplateDecl());
          }
        }

        return Base::TraverseTemplateArgumentLoc(argument);
      }

      bool VisitConceptReference(ConceptReference* reference)
      {
        recordDeclarationDependency(reference->getBeginLoc(), reference->getNamedConcept()->getLocation());
        return true;
      }

      bool VisitTypedefTypeLoc(TypedefTypeLoc typeLoc)
      {
        recordDeclarationDependency(typeLoc.getBeginLoc(), typeLoc.getTypePtr()->getDecl()->getLocation());
        return true;
      }

      bool VisitUsingTypeLoc(UsingTypeLoc typeLoc)
      {
        recordDeclarationDependency(typeLoc.getBeginLoc(), typeLoc.getTypePtr()->getDecl()->getLocation());
        return true;
      }

      bool VisitTagTypeLoc(TagTypeLoc typeLoc)
      {
        if (auto const* tag = typeLoc.getDecl(); tag->getDeclContext()->isRecord())
        {
          recordDeclarationDependency(typeLoc.getBeginLoc(), tag->getCanonicalDecl()->getLocation());
        }
        // 'struct X* next;' declares X if the header does not.
        else if (typeLoc.getElaboratedKeywordLoc().isInvalid() || typeLoc.getQualifierLoc())
        {
          recordMention(*tag, typeLoc.getBeginLoc());
        }

        return true;
      }

      bool VisitNamespaceAliasDecl(NamespaceAliasDecl* decl)
      {
        recordMention(*decl->getNamespace(), decl->getLocation());
        return true;
      }

      bool VisitTemplateSpecializationTypeLoc(TemplateSpecializationTypeLoc typeLoc)
      {
        if (!isMainFileUse(typeLoc.getBeginLoc()))
        {
          return true;
        }

        auto const* decl = typeLoc.getTypePtr()->getTemplateName().getAsTemplateDecl();
        recordTemplate(decl);

        if (decl == nullptr || (wrapperKind(decl) == Wrapper::None && !acceptsIncompleteArguments(*decl)))
        {
          forEachType(
            typeLoc.getTypePtr()->template_arguments(), [this](QualType argument) { recordEveryClass(argument); });
        }

        return true;
      }

      bool VisitDeducedTemplateSpecializationTypeLoc(DeducedTemplateSpecializationTypeLoc typeLoc)
      {
        if (isMainFileUse(typeLoc.getBeginLoc()))
        {
          recordTemplate(typeLoc.getTypePtr()->getTemplateName().getAsTemplateDecl());
        }

        return true;
      }

      bool VisitUsingDecl(UsingDecl* decl)
      {
        for (auto const* shadow : decl->shadows())
        {
          recordDeclarationDependency(decl->getLocation(), shadow->getTargetDecl()->getLocation());
        }

        return true;
      }

      bool VisitUsingEnumDecl(UsingEnumDecl* decl)
      {
        recordDeclarationDependency(decl->getLocation(), decl->getEnumDecl()->getLocation());
        return true;
      }

      bool VisitTypeTraitExpr(TypeTraitExpr* expr)
      {
        if (isMainFileUse(expr->getExprLoc()))
        {
          llvm::for_each(
            expr->getArgs(), [this](TypeSourceInfo const* argument) { recordEveryClass(argument->getType()); });
        }

        return true;
      }

      void recordWeakRefs(DeclaratorDecl const& decl)
      {
        visitType(
          decl.getType(),
          false,
          [&](CXXRecordDecl const* record)
          {
            if (record != nullptr &&
                llvm::none_of(weakRefs,
                              [&](WeakRef const& other)
                              { return other.declaration == &decl && declaresSameEntity(other.record, record); }))
            {
              weakRefs.push_back({.declaration = &decl, .record = record->getCanonicalDecl()});
            }
          });
      }

      bool VisitFieldDecl(FieldDecl* decl)
      {
        if (isMainHeaderUse(decl->getLocation()))
        {
          recordWeakRefs(*decl);
        }

        return true;
      }

      bool VisitParmVarDecl(ParmVarDecl* decl)
      {
        // The caller of a function that takes a smart pointer by value usually creates the object.
        if (QualType const type = decl->getType();
            isMainHeaderUse(decl->getLocation()) && (type->isPointerType() || type->isReferenceType()))
        {
          recordWeakRefs(*decl);
        }

        return true;
      }

      bool VisitVarDecl(VarDecl* decl)
      {
        if (!isMainFileUse(decl->getLocation()))
        {
          return true;
        }

        if (decl->isExceptionVariable())
        {
          recordEveryClass(decl->getType());
        }
        else if (decl->getType()->isDependentType())
        {
          recordOperand(decl->getInit());
        }
        else if (decl->getType()->isReferenceType() && !isa<DecompositionDecl>(decl) && !decl->isCXXForRangeDecl())
        {
          allowBinding(decl->getInit(), decl->getType());
        }

        return true;
      }

      bool VisitCXXCatchStmt(CXXCatchStmt* statement)
      {
        if (auto const type = statement->getCaughtType(); !type.isNull() && isMainFileUse(statement->getBeginLoc()))
        {
          recordEveryClass(type);
        }

        return true;
      }

      bool VisitFunctionDecl(FunctionDecl* decl)
      {
        if (!isMainFileUse(decl->getLocation()) || !decl->isThisDeclarationADefinition())
        {
          return true;
        }

        llvm::for_each(
          decl->parameters(), [this](ParmVarDecl const* parameter) { recordOwnedClasses(parameter->getType()); });

        // An inline or defaulted special member can destroy the members of its class.
        if (auto const* method = dyn_cast<CXXMethodDecl>(decl);
            method != nullptr && !method->isDeleted() &&
            (isa<CXXConstructorDecl, CXXDestructorDecl>(method) || method->isDefaulted()))
        {
          for (auto const& base : method->getParent()->bases())
          {
            recordOwnedClasses(base.getType());
          }

          for (auto const* field : method->getParent()->fields())
          {
            recordOwnedClasses(field->getType());
          }
        }

        return true;
      }

      bool VisitCXXMethodDecl(CXXMethodDecl* decl)
      {
        for (auto const* overridden : decl->overridden_methods())
        {
          if (isMainFileUse(decl->getLocation()) &&
              !ASTContext::hasSameType(decl->getReturnType(), overridden->getReturnType()))
          {
            recordEveryClass(decl->getReturnType());
          }
        }

        return true;
      }

      void recordLayoutUse(QualType type, SourceLocation location)
      {
        if (isMainFileUse(location))
        {
          // sizeof(pointer) and sizeof(wrapper) do not need the pointee's layout.
          visitWrittenType(type.getNonReferenceType());
        }
      }

      bool VisitUnaryExprOrTypeTraitExpr(UnaryExprOrTypeTraitExpr* expr)
      {
        recordLayoutUse(expr->getTypeOfArgument(), expr->getExprLoc());
        return true;
      }

      bool VisitCXXTypeidExpr(CXXTypeidExpr* expr)
      {
        recordLayoutUse(
          expr->isTypeOperand() ? expr->getTypeOperandSourceInfo()->getType() : expr->getExprOperand()->getType(),
          expr->getExprLoc());
        return true;
      }

      void recordPointeeLayout(Expr const* operand)
      {
        if (auto const type = operand->getType(); type->isPointerType())
        {
          recordLayoutUse(type->getPointeeType(), operand->getExprLoc());
        }
      }

      // A reference to the same type can bind to an object without looking into it.
      void allowBinding(Expr const* expr, QualType target = {})
      {
        if (expr != nullptr && expr->isGLValue() &&
            (target.isNull() || (target->isReferenceType() &&
                                 ASTContext::hasSameUnqualifiedType(target.getNonReferenceType(), expr->getType()))))
        {
          bindings.insert(expr);
        }

        // The traversal visits the list as written, not the converted list.
        if (auto const* list = dyn_cast_or_null<InitListExpr>(expr); list != nullptr && list->getNumInits() == 1)
        {
          allowBinding(list->getInit(0), target);
        }
      }

      void allowNestedBindings(Expr const* expr)
      {
        if (auto const* conditional = dyn_cast<AbstractConditionalOperator>(expr); conditional != nullptr)
        {
          allowBinding(conditional->getTrueExpr());
          allowBinding(conditional->getFalseExpr());
        }
        else if (auto const* comma = dyn_cast<BinaryOperator>(expr); comma != nullptr && comma->isCommaOp())
        {
          allowBinding(comma->getRHS());
        }
        else if (auto const* cast = dyn_cast<CastExpr>(expr); cast != nullptr && cast->getCastKind() == CK_NoOp)
        {
          allowBinding(cast->getSubExpr());
        }
        else if (auto const* parens = dyn_cast<ParenExpr>(expr); parens != nullptr)
        {
          allowBinding(parens->getSubExpr());
        }
      }

      bool VisitExpr(Expr* expr)
      {
        if (!isMainFileUse(expr->getExprLoc()))
        {
          return true;
        }

        if (bindings.erase(expr))
        {
          allowNestedBindings(expr);
          return true;
        }

        QualType const type = expr->getType();

        // A list of dependent initializers has no type.
        if (type.isNull())
        {
          return true;
        }

        if (type->isMemberPointerType())
        {
          recordEveryClass(type);
          return true;
        }

        if (!type->isRecordType())
        {
          return true;
        }

        auto const specialization = getSpecialization(type);

        // A standard smart pointer can inherit its members from an implementation class.
        if (auto const* cast = dyn_cast<ImplicitCastExpr>(expr);
            cast != nullptr &&
            wrapperKind(getSpecialization(cast->getSubExpr()->getType()).declaration) != Wrapper::None)
        {
          return true;
        }

        if (auto const kind = wrapperKind(specialization.declaration); kind != Wrapper::None)
        {
          // The members that destroy or replace the object are recorded with their calls.
          if (expr->isPRValue())
          {
            recordOwnedClasses(type);
          }

          return true;
        }

        if (specialization.declaration != nullptr && !specialization.declaration->isInStdNamespace())
        {
          recordEveryClass(type);
        }

        recordStrongRef(recordOf(type));
        forEachType(specialization.arguments, [this](QualType argument) { visitWrittenType(argument); });

        if (specialization.declaration != nullptr || expr->isPRValue())
        {
          recordOwnedClasses(type);
        }

        return true;
      }

      // The expression can be converted to a type that only the instantiation or the runtime knows.
      void recordOperand(Expr const* expr)
      {
        if (expr == nullptr)
        {
          return;
        }

        if (isa<InitListExpr, ParenListExpr>(expr))
        {
          llvm::for_each(expr->children(), [this](Stmt const* child) { recordOperand(dyn_cast<Expr>(child)); });
        }
        else if (auto const type = expr->IgnoreImpCasts()->getType(); !type.isNull())
        {
          recordEveryClass(type);
        }
      }

      // Whether the operands of this statement are only copied, compared or passed on, or examined elsewhere.
      static bool acceptsIncompleteOperands(Stmt const& statement)
      {
        if (auto const* cast = dyn_cast<CastExpr>(&statement); cast != nullptr)
        {
          // Even an identity dynamic_cast needs the definition.
          return !isa<CXXDynamicCastExpr>(cast) && cast->getCastKind() != CK_Dependent;
        }

        if (isa<UnaryOperator, BinaryOperator, AbstractConditionalOperator>(statement))
        {
          return !cast<Expr>(statement).isTypeDependent();
        }

        return isa<ParenExpr,
                   ArraySubscriptExpr,
                   MemberExpr,
                   CallExpr,
                   CXXConstructExpr,
                   CXXInheritedCtorInitExpr,
                   InitListExpr,
                   ParenListExpr,
                   CXXParenListInitExpr,
                   DesignatedInitExpr,
                   CXXNewExpr,
                   CXXDeleteExpr,
                   LambdaExpr,
                   FullExpr,
                   OpaqueValueExpr,
                   MaterializeTemporaryExpr,
                   CXXBindTemporaryExpr,
                   CXXDefaultArgExpr,
                   CXXDefaultInitExpr,
                   CXXStdInitializerListExpr,
                   ArrayInitLoopExpr,
                   UnaryExprOrTypeTraitExpr,
                   CXXTypeidExpr,
                   CXXNoexceptExpr,
                   CXXRewrittenBinaryOperator,
                   UnresolvedMemberExpr,
                   CXXDependentScopeMemberExpr>(statement) ||
               isa<CompoundStmt,
                   DeclStmt,
                   IfStmt,
                   SwitchStmt,
                   SwitchCase,
                   WhileStmt,
                   DoStmt,
                   ForStmt,
                   CXXForRangeStmt,
                   LabelStmt,
                   AttributedStmt,
                   ReturnStmt,
                   CXXTryStmt,
                   CXXCatchStmt>(statement);
      }

      bool VisitStmt(Stmt* statement)
      {
        if (isMainFileUse(statement->getBeginLoc()) && !acceptsIncompleteOperands(*statement))
        {
          llvm::for_each(
            statement->children(), [this](Stmt const* child) { recordOperand(dyn_cast_or_null<Expr>(child)); });
        }

        return true;
      }

      bool VisitCompoundStmt(CompoundStmt* statement)
      {
        for (auto const* child : statement->body())
        {
          allowBinding(dyn_cast<Expr>(child));
        }

        return true;
      }

      bool VisitReturnStmt(ReturnStmt* statement)
      {
        if (function != nullptr && !function->getReturnType()->isDependentType())
        {
          allowBinding(statement->getRetValue(), function->getReturnType());
        }
        else
        {
          recordOperand(statement->getRetValue());
        }

        return true;
      }

      bool VisitUnaryOperator(UnaryOperator* expr)
      {
        if (expr->isIncrementDecrementOp())
        {
          recordPointeeLayout(expr->getSubExpr());
        }
        else if (expr->getOpcode() == UO_AddrOf)
        {
          allowBinding(expr->getSubExpr());
        }

        return true;
      }

      bool VisitBinaryOperator(BinaryOperator* expr)
      {
        if (expr->isAdditiveOp() || expr->getOpcode() == BO_AddAssign || expr->getOpcode() == BO_SubAssign ||
            expr->getOpcode() == BO_PtrMemI)
        {
          recordPointeeLayout(expr->getLHS());
          recordPointeeLayout(expr->getRHS());
        }

        return true;
      }

      bool VisitArraySubscriptExpr(ArraySubscriptExpr* expr)
      {
        recordPointeeLayout(expr->getBase());
        return true;
      }

      void recordClassUse(QualType type)
      {
        recordStrongRef(type->getPointeeOrArrayElementType()->getAsCXXRecordDecl());
      }

      bool VisitCastExpr(CastExpr* expr)
      {
        if (auto const kind = expr->getCastKind(); kind == CK_ToVoid)
        {
          allowBinding(expr->getSubExpr());
        }
        else if ((kind == CK_DerivedToBase || kind == CK_UncheckedDerivedToBase || kind == CK_BaseToDerived ||
                  kind == CK_Dynamic) &&
                 isMainFileUse(expr->getExprLoc()))
        {
          recordClassUse(expr->getSubExpr()->getType());
          recordClassUse(expr->getType());
        }

        return true;
      }

      bool VisitMemberExpr(MemberExpr* expr)
      {
        if (!isMainFileUse(expr->getExprLoc()))
        {
          return true;
        }

        if (expr->isArrow())
        {
          recordPointeeLayout(expr->getBase());
        }

        if (auto const* owner = dyn_cast<CXXRecordDecl>(expr->getMemberDecl()->getDeclContext()); owner != nullptr)
        {
          recordStrongRef(owner);
        }

        return true;
      }

      // The members of a class can be overloaded or have dependent arguments.
      bool VisitUnresolvedMemberExpr(UnresolvedMemberExpr* expr)
      {
        if (expr->isArrow())
        {
          recordLayoutUse(expr->getBaseType()->getPointeeType(), expr->getExprLoc());
        }

        return true;
      }

      bool VisitCXXDependentScopeMemberExpr(CXXDependentScopeMemberExpr* expr)
      {
        if (expr->isArrow() && !expr->getBaseType()->getPointeeType().isNull())
        {
          recordLayoutUse(expr->getBaseType()->getPointeeType(), expr->getExprLoc());
        }

        return true;
      }

      bool VisitOverloadExpr(OverloadExpr* expr)
      {
        for (auto const* declaration : expr->decls())
        {
          recordDeclarationDependency(expr->getExprLoc(), declaration->getUnderlyingDecl()->getLocation());
        }

        return true;
      }

      bool VisitDeclRefExpr(DeclRefExpr* expr)
      {
        if (!isMainFileUse(expr->getExprLoc()))
        {
          return true;
        }

        auto const* declaration = expr->getDecl();

        if (auto const* method = dyn_cast<CXXMethodDecl>(declaration); method != nullptr)
        {
          recordStrongRef(method->getParent());
        }
        else if (auto const* variable = dyn_cast<VarDecl>(declaration);
                 isa<FunctionDecl>(declaration) || (variable != nullptr && variable->isFileVarDecl()))
        {
          recordStrongFileID(declaration->getLocation());
        }
        // An opaque enum declaration names the type but not its enumerators.
        else if (auto const* enumerator = dyn_cast<EnumConstantDecl>(declaration); enumerator != nullptr)
        {
          recordStrongFileID(enumerator->getLocation());
        }

        return true;
      }

      static bool isOpaqueFunction(ValueDecl const& declaration)
      {
        auto const* callee = dyn_cast<FunctionDecl>(&declaration);
        return callee != nullptr && isOpaqueTemplate(*callee);
      }

      bool TraverseDeclRefExpr(DeclRefExpr* expr, DataRecursionQueue* queue = nullptr)
      {
        auto const typeScope = llvm::SaveAndRestore<bool>{isInsideType, isOpaqueFunction(*expr->getDecl())};
        return Base::TraverseDeclRefExpr(expr, queue);
      }

      bool TraverseMemberExpr(MemberExpr* expr, DataRecursionQueue* queue = nullptr)
      {
        auto const typeScope = llvm::SaveAndRestore<bool>{isInsideType, isOpaqueFunction(*expr->getMemberDecl())};
        return Base::TraverseMemberExpr(expr, queue);
      }

      void recordTemplateArguments(FunctionDecl const& callee)
      {
        if (auto const* arguments = callee.getTemplateSpecializationArgs();
            arguments != nullptr && !isOpaqueTemplate(callee))
        {
          forEachType(arguments->asArray(), [this](QualType argument) { recordEveryUse(argument); });
        }
      }

      void recordArguments(ArrayRef<Expr const*> arguments)
      {
        llvm::for_each(arguments, [this](Expr const* argument) { recordOperand(argument); });
      }

      // The definition of an argument can decide which functions the compiler finds and examines.
      static bool isIndependentCall(CallExpr const& expr, FunctionDecl const& callee)
      {
        return !expr.usesADL() && hasOnlyIndependentOverloads(callee) &&
               (callee.getBuiltinID() == 0 ||
                !callee.getASTContext().BuiltinInfo.hasCustomTypechecking(callee.getBuiltinID()));
      }

      void allowReferenceArguments(FunctionDecl const& callee, ArrayRef<Expr const*> arguments)
      {
        for (auto const& [parameter, argument] : llvm::zip(callee.parameters(), arguments))
        {
          allowBinding(argument, parameter->getType());
        }
      }

      bool VisitCallExpr(CallExpr* expr)
      {
        if (!isMainFileUse(expr->getExprLoc()))
        {
          return true;
        }

        auto const* callee = expr->getDirectCallee();
        auto const arguments = ArrayRef<Expr const*>{expr->getArgs(), expr->getNumArgs()};

        if (callee == nullptr)
        {
          // Argument-dependent lookup can still find functions of the omitted header.
          if (expr->isTypeDependent() || expr->getCallee()->isTypeDependent())
          {
            recordArguments(arguments);
          }

          return true;
        }

        if (auto const* operation = dyn_cast<CXXOperatorCallExpr>(expr); operation != nullptr)
        {
          visitOperatorCall(*operation, *callee, arguments);
          return true;
        }

        // These only change the type of a reference.
        if (callee->isInStdNamespace() && callee->getIdentifier() != nullptr &&
            llvm::is_contained({"move", "forward", "addressof", "as_const"}, callee->getName()) &&
            callee->getNumParams() == 1)
        {
          allowBinding(arguments.front());
          return true;
        }

        if (!callee->isInStdNamespace() && !isIndependentCall(*expr, *callee))
        {
          recordArguments(arguments);
        }

        recordTemplateArguments(*callee);
        allowReferenceArguments(*callee, arguments);
        return true;
      }

      // Comparing two smart pointers of one type compares their addresses.
      static bool isAddressComparison(CXXOperatorCallExpr const& expr,
                                      FunctionDecl const& callee,
                                      ArrayRef<Expr const*> arguments)
      {
        return expr.isComparisonOp() && callee.isInStdNamespace() && arguments.size() == 2 &&
               (llvm::any_of(arguments, [](Expr const* argument) { return argument->getType()->isNullPtrType(); }) ||
                ASTContext::hasSameUnqualifiedType(arguments.front()->getType(), arguments.back()->getType()));
      }

      static bool isAtomicPointer(Expr const& object)
      {
        auto const* declaration = getSpecialization(object.getType().getNonReferenceType()).declaration;
        return declaration != nullptr && declaration->isInStdNamespace() &&
               llvm::is_contained({"atomic", "atomic_ref"}, declaration->getName());
      }

      void visitOperatorCall(CXXOperatorCallExpr const& expr,
                             FunctionDecl const& callee,
                             ArrayRef<Expr const*> arguments)
      {
        // In libc++, dereferencing a std::unique_ptr calls a member template.
        bool const isDereference =
          expr.getOperator() == OO_Star && arguments.size() == 1 &&
          wrapperKind(getSpecialization(arguments.front()->IgnoreParenImpCasts()->getType()).declaration) !=
            Wrapper::None;

        if (!isDereference && !isAddressComparison(expr, callee, arguments))
        {
          recordTemplateArguments(callee);
        }

        // Except for an assignment, the operators of an atomic pointer move it.
        if (auto const& object = *arguments.front()->IgnoreParenImpCasts();
            expr.getOperator() != OO_Equal && isAtomicPointer(object))
        {
          recordEveryClass(object.getType());
        }

        if (expr.getOperator() == OO_Call)
        {
          allowReferenceArguments(callee, arguments.drop_front());
        }

        if (expr.getOperator() == OO_Equal)
        {
          recordOwnedClasses(arguments.front()->IgnoreParenImpCasts()->getType());
        }
      }

      bool VisitCXXMemberCallExpr(CXXMemberCallExpr* expr)
      {
        auto const* method = expr->getMethodDecl();

        if (method == nullptr || !isMainFileUse(expr->getExprLoc()))
        {
          return true;
        }

        if (method->getIdentifier() == nullptr
              ? !isa<CXXConversionDecl>(method)
              : !llvm::is_contained({"get", "release", "get_deleter"}, method->getName()))
        {
          // Even a no-argument reset can instantiate unique_ptr's default deleter.
          auto const type = expr->getImplicitObjectArgument()->IgnoreParenImpCasts()->getType();
          recordOwnedClasses(type->isPointerType() ? type->getPointeeType() : type);
        }

        if (auto const& object = *expr->getImplicitObjectArgument()->IgnoreParenImpCasts();
            method->getIdentifier() != nullptr && method->getName().starts_with("fetch_") && isAtomicPointer(object))
        {
          recordEveryClass(object.getType());
        }

        return true;
      }

      bool VisitCXXConstructExpr(CXXConstructExpr* expr)
      {
        if (auto const& constructor = *expr->getConstructor(); isMainFileUse(expr->getExprLoc()))
        {
          // Constructing a shared_ptr from a raw pointer must establish how to delete it.
          auto const arguments = ArrayRef<Expr const*>{expr->getArgs(), expr->getNumArgs()};

          if (!constructor.isInStdNamespace() && !hasOnlyIndependentOverloads(constructor))
          {
            recordArguments(arguments);
          }

          recordTemplateArguments(constructor);
          allowReferenceArguments(constructor, arguments);
        }

        return true;
      }

      bool VisitCXXDeleteExpr(CXXDeleteExpr* expr)
      {
        if (isMainFileUse(expr->getExprLoc()) && !expr->getDestroyedType().isNull())
        {
          recordEveryUse(expr->getDestroyedType());
        }

        return true;
      }

      bool VisitCXXNewExpr(CXXNewExpr* expr)
      {
        if (auto const* allocate = expr->getOperatorNew(); allocate != nullptr)
        {
          recordDeclarationDependency(expr->getExprLoc(), allocate->getLocation());
        }

        return true;
      }

      void populateStrongFileIDs()
      {
        for (auto const* record : strongRefs)
        {
          for (auto const* redecl : record->redecls())
          {
            if (redecl->getLocation().isValid() && redecl->isThisDeclarationADefinition())
            {
              strongFileIDs.insert(sm->getFileID(sm->getExpansionLoc(redecl->getLocation())));
            }
          }
        }
      }

      // An include that the command line added is not in the source.
      bool isIncludedFromMainFile(FileID file) const
      {
        while (file.isValid() && file != sm->getMainFileID())
        {
          file = sm->getFileID(sm->getIncludeLoc(file));
        }

        return file.isValid();
      }

      FileID definingFile(CXXRecordDecl const& record) const
      {
        auto const* definition = record.getDefinition();
        return definition != nullptr && definition->getLocation().isValid()
                 ? sm->getFileID(sm->getExpansionLoc(definition->getLocation()))
                 : FileID{};
      }

      bool isReplaceable(CXXRecordDecl const& record, FileID refFile) const
      {
        if (llvm::any_of(record.redecls(),
                         [&](TagDecl const* redecl)
                         {
                           return redecl->getLocation().isValid() &&
                                  sm->getFileID(sm->getExpansionLoc(redecl->getLocation())) == refFile;
                         }))
        {
          return false;
        }

        auto const definitionFile = definingFile(record);
        return definitionFile.isValid() && !strongFileIDs.contains(definitionFile) &&
               isIncludedFromMainFile(definitionFile) &&
               llvm::none_of(directives,
                             [&](Directive const& directive)
                             {
                               return directive.file == definitionFile &&
                                      directive.nominated->Encloses(record.getDeclContext());
                             });
      }

      // Canonical types erase aliases. Check the original declaration
      // so HandleList<Item> qualifies but unique_ptr<ItemAlias> does not.
      static bool hasWrittenRecord(QualType type, CXXRecordDecl const* record)
      {
        if (type->getAs<TypedefType>() != nullptr)
        {
          return false;
        }

        if (type->isArrayType())
        {
          return hasWrittenRecord(QualType{type->getPointeeOrArrayElementType(), 0}, record);
        }

        if (type->isPointerType() || type->isReferenceType())
        {
          return hasWrittenRecord(type->getPointeeType(), record);
        }

        auto const* specialization = type->getAs<TemplateSpecializationType>();

        if (specialization == nullptr || !specialization->isTypeAlias())
        {
          if (auto const* named = type->getAsCXXRecordDecl(); named != nullptr && named->getCanonicalDecl() == record)
          {
            return true;
          }
        }

        if (specialization == nullptr)
        {
          return false;
        }

        return llvm::any_of(
          specialization->template_arguments(),
          [&](TemplateArgument const& argument)
          { return argument.getKind() == TemplateArgument::Type && hasWrittenRecord(argument.getAsType(), record); });
      }

      bool isReportable(WeakRef const& ref) const
      {
        auto const& record = *ref.record;
        auto const& declaration = *ref.declaration;
        return !record.getDeclContext()->isRecord() && !isa<ClassTemplateSpecializationDecl>(record) &&
               !strongRefs.contains(&record) && record.getLocation().isValid() &&
               !sm->isInSystemHeader(record.getLocation()) && hasWrittenRecord(declaration.getType(), &record) &&
               isReplaceable(record, sm->getFileID(sm->getExpansionLoc(declaration.getLocation())));
      }

      // The user forward-declares only the reported classes. For each other name, a header that declares it stays.
      void retainOtherProviders()
      {
        for (auto count = strongFileIDs.size() + 1; count != strongFileIDs.size();)
        {
          count = strongFileIDs.size();
          auto reported = llvm::DenseSet<Decl const*>{};
          auto omitted = llvm::DenseSet<FileID>{};

          for (auto const& ref : weakRefs)
          {
            if (isReportable(ref))
            {
              reported.insert(ref.record);
              omitted.insert(definingFile(*ref.record));
            }
          }

          for (auto const& [declaration, files] : providers)
          {
            if (!reported.contains(declaration) &&
                llvm::all_of(files, [&](FileID file) { return omitted.contains(file); }))
            {
              strongFileIDs.insert(files.front());
              omitted.erase(files.front());
            }
          }
        }
      }

      void report(StrictForwardDeclarationCheck& check) const
      {
        for (auto const& ref : weakRefs)
        {
          if (isReportable(ref))
          {
            // A forward declaration has to repeat inline namespaces.
            auto policy = PrintingPolicy{ref.record->getASTContext().getPrintingPolicy()};
            policy.SuppressInlineNamespace = llvm::to_underlying(PrintingPolicy::SuppressInlineNamespaceMode::None);
            auto name = std::string{};
            auto stream = llvm::raw_string_ostream{name};
            ref.record->printQualifiedName(stream, policy);

            check.diag(
              ref.declaration->getLocation(), "use forward declaration instead of including the header for %1 '%0'")
              << name << ref.record->getKindName();
          }
        }
      }
    };

    // The syntax tree does not show which headers supply the macros of the main file.
    class MacroUses : public PPCallbacks
    {
    public:
      MacroUses(SourceManager const& sources, llvm::DenseSet<FileID>& files)
        : _sources{sources}, _files{files}
      {
      }

      void MacroExpands(Token const& name,
                        MacroDefinition const& macro,
                        SourceRange /*range*/,
                        MacroArgs const* /*args*/) override
      {
        record(name, macro);
      }

      void Defined(Token const& name, MacroDefinition const& macro, SourceRange /*range*/) override
      {
        record(name, macro);
      }
      void Ifdef(SourceLocation /*loc*/, Token const& name, MacroDefinition const& macro) override
      {
        record(name, macro);
      }
      void Ifndef(SourceLocation /*loc*/, Token const& name, MacroDefinition const& macro) override
      {
        record(name, macro);
      }
      void Elifdef(SourceLocation /*loc*/, Token const& name, MacroDefinition const& macro) override
      {
        record(name, macro);
      }
      void Elifndef(SourceLocation /*loc*/, Token const& name, MacroDefinition const& macro) override
      {
        record(name, macro);
      }

    private:
      void record(Token const& name, MacroDefinition const& macro)
      {
        if (auto const* info = macro.getMacroInfo();
            info != nullptr && _sources.isInMainFile(_sources.getExpansionLoc(name.getLocation())))
        {
          _files.insert(_sources.getFileID(info->getDefinitionLoc()));
        }
      }

      SourceManager const& _sources;
      llvm::DenseSet<FileID>& _files;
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

  void StrictForwardDeclarationCheck::registerPPCallbacks(SourceManager const& sources,
                                                          Preprocessor* preprocessor,
                                                          Preprocessor* /*moduleExpander*/)
  {
    preprocessor->addPPCallbacks(std::make_unique<MacroUses>(sources, _macroFiles));
  }

  void StrictForwardDeclarationCheck::onEndOfTranslationUnit()
  {
    _macroFiles.clear();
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
    visitor.strongFileIDs = _macroFiles;
    visitor.TraverseAST(*result.Context);

    if (visitor.weakRefs.empty())
    {
      return;
    }

    visitor.populateStrongFileIDs();

    visitor.retainOtherProviders();
    visitor.report(*this);
  }
} // namespace clang::tidy::aobus
