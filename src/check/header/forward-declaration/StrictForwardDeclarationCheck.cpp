// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "StrictForwardDeclarationCheck.h"

#include "IncludeGraph.h"
#include "IncompleteElements.h"
#include "Snapshot.h"
#include "SourceVariant.h"
#include "analysis/ClassFinder.h"
#include "analysis/QualifiedNames.h"
#include "analysis/SemaQuery.h"
#include "analysis/ValueTypes.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTConcept.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/PrettyPrinter.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/FileEntry.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <clang/Sema/Sema.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/MapVector.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLForwardCompat.h>
#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/ADT/SetVector.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/Twine.h>
#include <llvm/Support/raw_ostream.h>

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    // Each attempt takes about as long as the original compilation. The first one finds most classes that have to stay
    // complete, and the second one usually succeeds. An attempt compares the other files only if nothing else is wrong.
    constexpr std::int32_t kMaxCompilations = 4;

    struct Suggestion final
    {
      DeclaratorDecl const* declaration;
      CXXRecordDecl const* record;
    };

    // Canonical types erase aliases. Check the original declaration
    // so HandleList<Item> qualifies but unique_ptr<ItemAlias> does not.
    bool hasWrittenRecord(QualType type, CXXRecordDecl const& record)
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

      if (specialization == nullptr)
      {
        return declaresSameEntity(type->getAsCXXRecordDecl(), &record);
      }

      return llvm::any_of(
        specialization->template_arguments(),
        [&](TemplateArgument const& argument)
        { return argument.getKind() == TemplateArgument::Type && hasWrittenRecord(argument.getAsType(), record); });
    }

    bool isHeaderName(StringRef name)
    {
      return name.ends_with(".h") || name.ends_with(".hpp");
    }

    // Finds the declarations that might only need the name of a class, and what else the main file uses. The compiler
    // decides about the former. The latter avoids attempts that cannot succeed, and covers what the compiler cannot
    // see: a template can need more where it is instantiated.
    //
    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    class MainFileVisitor final : public RecursiveASTVisitor<MainFileVisitor>
    {
    public:
      using Base = RecursiveASTVisitor<MainFileVisitor>;

      MainFileVisitor(SourceManager const& sources, ArrayRef<StringRef> customSmartPointerNames)
        : _sources{sources}, _customSmartPointerNames{customSmartPointerNames}
      {
      }

      ArrayRef<Suggestion> getSuggestions() const { return _suggestions; }

      // The files that declare each entity that the main file names but does not declare.
      auto const& getMentions() const { return _mentions; }

      ArrayRef<CXXRecordDecl const*> getCompleteClasses() const { return _completeClasses.getArrayRef(); }

      bool TraverseDecl(Decl* declaration)
      {
        // Another file cannot use a declaration on behalf of the main file.
        if (declaration != nullptr && !isa<TranslationUnitDecl>(declaration) &&
            declaration->getLexicalDeclContext()->isFileContext())
        {
          auto const begin = _sources.getExpansionLoc(declaration->getBeginLoc());

          if (begin.isValid() && !_sources.isInMainFile(begin) &&
              _sources.isWrittenInSameFile(begin, _sources.getExpansionLoc(declaration->getEndLoc())))
          {
            return true;
          }
        }

        return Base::TraverseDecl(declaration);
      }

      bool VisitFieldDecl(FieldDecl* field)
      {
        suggest(*field);
        needObject(field->getType(), field->getLocation());
        needOperand(field->getType(), field->hasInClassInitializer() ? field->getInClassInitializer() : nullptr);
        return true;
      }

      bool VisitVarDecl(VarDecl* variable)
      {
        // The caller of a function that takes a smart pointer by value usually creates the object.
        if (auto const type = variable->getType(); isa<ParmVarDecl>(variable))
        {
          if (type->isPointerType() || type->isReferenceType())
          {
            suggest(*variable);
          }
        }
        else
        {
          needObject(type, variable->getLocation());
          needOperand(type, variable->getInit());
        }

        return true;
      }

      bool TraverseConstructorInitializer(CXXCtorInitializer* initializer)
      {
        auto const* member = initializer->getAnyMember();
        // Without a member, this initializes a base class or delegates to another constructor.
        needOperand(
          member != nullptr ? member->getType() : initializer->getTypeSourceInfo()->getType(), initializer->getInit());
        return Base::TraverseConstructorInitializer(initializer);
      }

      bool VisitFunctionDecl(FunctionDecl* function)
      {
        if (function->getReturnType()->isDependentType() && function->isThisDeclarationADefinition())
        {
          needReturnedValues(function->getReturnType(), function->getBody());
        }

        // The base class omits the condition of explicit.
        return TraverseStmt(ExplicitSpecifier::getFromDecl(function).getExpr());
      }

      bool VisitDeclRefExpr(DeclRefExpr* reference)
      {
        mention(*reference->getDecl(), reference->getLocation());
        mention(*reference->getFoundDecl(), reference->getLocation());
        return true;
      }

      bool VisitMemberExpr(MemberExpr* member)
      {
        mention(*member->getMemberDecl(), member->getMemberLoc());
        return true;
      }

      bool VisitCXXConstructExpr(CXXConstructExpr* construct)
      {
        mention(*construct->getConstructor(), construct->getLocation());
        return true;
      }

      bool VisitOverloadExpr(OverloadExpr* overloads)
      {
        for (auto const* declaration : overloads->decls())
        {
          mention(*declaration, overloads->getNameLoc());
        }

        needClasses(overloads->template_arguments());
        return true;
      }

      // An instantiation can convert these operands, or find other functions for them.
      bool VisitExpr(Expr* expression)
      {
        auto const isDependent = [](Stmt const* child)
        {
          auto const* operand = dyn_cast_or_null<Expr>(child);
          return operand != nullptr && operand->isTypeDependent();
        };

        if (isa<MemberExpr>(expression) ||
            (!expression->isTypeDependent() && llvm::none_of(expression->children(), isDependent)))
        {
          return true;
        }

        needOperand(expression);

        for (auto const* child : expression->children())
        {
          needOperand(dyn_cast_or_null<Expr>(child));
        }

        return true;
      }

      bool VisitTagTypeLoc(TagTypeLoc typeLoc)
      {
        // 'struct X* next;' declares X if the header does not.
        if (typeLoc.getElaboratedKeywordLoc().isInvalid() || typeLoc.getQualifierLoc())
        {
          mention(*typeLoc.getDecl(), typeLoc.getBeginLoc());
        }

        return true;
      }

      bool VisitTypedefTypeLoc(TypedefTypeLoc typeLoc)
      {
        mention(*typeLoc.getTypePtr()->getDecl(), typeLoc.getBeginLoc());
        return true;
      }

      bool VisitUsingTypeLoc(UsingTypeLoc typeLoc)
      {
        mention(*typeLoc.getTypePtr()->getDecl(), typeLoc.getBeginLoc());
        return true;
      }

      bool VisitTemplateSpecializationTypeLoc(TemplateSpecializationTypeLoc typeLoc)
      {
        auto const* type = typeLoc.getTypePtr();
        auto const* declaration = type->getTemplateName().getAsTemplateDecl();

        if (declaration != nullptr)
        {
          mention(*declaration, typeLoc.getBeginLoc());
        }

        // Where an instantiation selects a specialization, the class can already be incomplete.
        if (type->isDependentType())
        {
          bool const isStandard = declaration != nullptr && declaration->isInStdNamespace();

          for (auto const argument : typeArguments(type->template_arguments()))
          {
            // The containers and smart pointers of the library do not look into what they only point to.
            isStandard ? needObject(argument, typeLoc.getBeginLoc()) : needClasses(argument, typeLoc.getBeginLoc());
          }
        }

        return true;
      }

      // Clang decides about a constraint without a template parameter now, but not about 'Assignable<X> auto'.
      bool VisitConceptReference(ConceptReference* reference)
      {
        if (auto const* written = reference->getTemplateArgsAsWritten(); written != nullptr)
        {
          needClasses(written->arguments());
        }

        return true;
      }

      bool VisitTypeTraitExpr(TypeTraitExpr* trait)
      {
        for (auto const* argument : trait->isValueDependent() ? trait->getArgs() : ArrayRef<TypeSourceInfo*>{})
        {
          needClasses(argument->getType(), trait->getBeginLoc());
        }

        return true;
      }

      bool VisitDependentScopeDeclRefExpr(DependentScopeDeclRefExpr* reference)
      {
        needClasses(reference->template_arguments());
        return true;
      }

      bool VisitCXXDependentScopeMemberExpr(CXXDependentScopeMemberExpr* member)
      {
        needClasses(member->template_arguments());
        return true;
      }

      // In the Microsoft ABI, the definition of the class determines the size.
      bool VisitMemberPointerTypeLoc(MemberPointerTypeLoc typeLoc)
      {
        if (auto const* record = typeLoc.getTypePtr()->getMostRecentCXXRecordDecl(); record != nullptr)
        {
          needDefinition(*record, typeLoc.getBeginLoc());
        }

        return true;
      }

    private:
      bool isInMainFile(SourceLocation location) const
      {
        return location.isValid() && _sources.isInMainFile(_sources.getExpansionLoc(location));
      }

      bool isSmartPointer(TemplateDecl const& declaration) const
      {
        // A weak_ptr only observes an object that a shared_ptr manages.
        return (declaration.isInStdNamespace() &&
                (declaration.getName() == "shared_ptr" || declaration.getName() == "unique_ptr")) ||
               llvm::any_of(_customSmartPointerNames,
                            [&](StringRef name)
                            {
                              return name.contains("::")
                                       ? hasQualifiedName(declaration, name)
                                       : declaration.getDeclName().isIdentifier() && name == declaration.getName();
                            });
      }

      void suggest(DeclaratorDecl const& declaration)
      {
        if (!isInMainFile(declaration.getLocation()) ||
            _sources.isInSystemHeader(_sources.getSpellingLoc(declaration.getLocation())))
        {
          return;
        }

        auto const suggestClass = [&](CXXRecordDecl const& record)
        {
          if (hasWrittenRecord(declaration.getType(), record) &&
              llvm::none_of(_suggestions,
                            [&](Suggestion const& other)
                            { return other.declaration == &declaration && declaresSameEntity(other.record, &record); }))
          {
            _suggestions.push_back({.declaration = &declaration, .record = &record});
          }
        };

        auto const suggestPointee = [&](CXXRecordDecl const& record, bool isPointee)
        {
          if (isPointee)
          {
            suggestClass(record);
          }

          if (auto const [pointer, arguments] = getSpecialization(record.getASTContext().getCanonicalTagType(&record));
              pointer != nullptr && isSmartPointer(*pointer))
          {
            auto const argument = typeArgumentAt(arguments, 0);
            auto const* pointee = argument.isNull() ? nullptr : argument->getAsCXXRecordDecl();

            if (pointee != nullptr)
            {
              suggestClass(*pointee);
            }
          }
        };
        ClassFinder{suggestPointee}.visit(declaration.getType());
      }

      void mention(NamedDecl const& declaration, SourceLocation location)
      {
        // Clang makes the function from the latest declaration of the template, but any of them is enough.
        if (auto const* function = dyn_cast<FunctionDecl>(&declaration);
            function != nullptr && function->getPrimaryTemplate() != nullptr &&
            function->getTemplateSpecializationKind() != TSK_ExplicitSpecialization)
        {
          mention(*function->getPrimaryTemplate(), location);
          return;
        }

        if (!isInMainFile(location) || _mentions.contains(declaration.getCanonicalDecl()))
        {
          return;
        }

        auto files = SmallVector<FileEntry const*, 1>{};

        for (auto const* redeclaration : declaration.redecls())
        {
          auto const place = _sources.getExpansionLoc(redeclaration->getLocation());

          if (!_sources.isInMainFile(place))
          {
            files.push_back(_sources.getFileEntryForID(_sources.getFileID(place)));
          }
          else if (redeclaration->getLocation() == location ||
                   _sources.isBeforeInTranslationUnit(redeclaration->getLocation(), location))
          {
            return;
          }
        }

        if (!files.empty())
        {
          _mentions.insert({declaration.getCanonicalDecl(), std::move(files)});
        }
      }

      void needDefinition(CXXRecordDecl const& record, SourceLocation location)
      {
        if (isInMainFile(location))
        {
          _completeClasses.insert(record.getCanonicalDecl());
        }
      }

      void needObject(QualType type, SourceLocation location)
      {
        if (auto const* record = type->getBaseElementTypeUnsafe()->getAsCXXRecordDecl(); record != nullptr)
        {
          needDefinition(*record, location);
        }
      }

      void needClasses(QualType type, SourceLocation location)
      {
        auto const need = [&](CXXRecordDecl const& record, bool /*isPointee*/) { needDefinition(record, location); };
        ClassFinder{need}.visit(type);
      }

      void needClasses(ArrayRef<TemplateArgumentLoc> arguments)
      {
        for (auto const& argument : arguments)
        {
          if (argument.getArgument().getKind() == TemplateArgument::Type)
          {
            needClasses(argument.getArgument().getAsType(), argument.getLocation());
          }
        }
      }

      void needOperand(Expr const* operand)
      {
        // Clang decides about the elements when it knows the type of the object.
        if (isa_and_nonnull<ParenListExpr, InitListExpr>(operand))
        {
          for (auto const* element : operand->children())
          {
            needOperand(dyn_cast_or_null<Expr>(element));
          }
        }
        else if (operand != nullptr)
        {
          needClasses(operand->getType(), operand->getExprLoc());
        }
      }

      // Only an instantiation initializes an object of a dependent type.
      void needOperand(QualType objectType, Expr const* initializer)
      {
        if (objectType->isDependentType())
        {
          needOperand(initializer);
        }
      }

      void needReturnedValues(QualType returnType, Stmt const* statement)
      {
        if (statement == nullptr || isa<LambdaExpr>(statement))
        {
          return;
        }

        if (auto const* returned = dyn_cast<ReturnStmt>(statement); returned != nullptr)
        {
          needOperand(returnType, returned->getRetValue());
        }

        for (auto const* child : statement->children())
        {
          needReturnedValues(returnType, child);
        }
      }

      SourceManager const& _sources;
      ArrayRef<StringRef> _customSmartPointerNames;
      std::vector<Suggestion> _suggestions;
      llvm::MapVector<Decl const*, SmallVector<FileEntry const*, 1>> _mentions;
      llvm::SetVector<CXXRecordDecl const*> _completeClasses;
    };

    std::string qualifiedName(CXXRecordDecl const& record)
    {
      // A forward declaration has to repeat inline namespaces.
      auto policy = PrintingPolicy{record.getASTContext().getPrintingPolicy()};
      policy.SuppressInlineNamespace = llvm::to_underlying(PrintingPolicy::SuppressInlineNamespaceMode::None);
      auto name = std::string{};
      auto stream = llvm::raw_string_ostream{name};
      record.printQualifiedName(stream, policy);
      return name;
    }

    std::string forwardDeclaration(CXXRecordDecl const& record)
    {
      auto text = (Twine{record.getKindName()} + " " + record.getName() + ";").str();

      for (auto const* scope = record.getDeclContext(); scope != nullptr; scope = scope->getParent())
      {
        if (auto const* space = dyn_cast<NamespaceDecl>(scope); space != nullptr)
        {
          text =
            (Twine{space->isInline() ? "inline " : ""} + "namespace " + space->getName() + " { " + text + " }").str();
        }
      }

      return text + '\n';
    }

    bool containsWord(StringRef text, StringRef word)
    {
      for (auto position = text.find(word); position != StringRef::npos; position = text.find(word, position + 1))
      {
        if (auto const end = position + word.size();
            (position == 0 || !isAsciiIdentifierContinue(text[position - 1])) &&
            (end == text.size() || !isAsciiIdentifierContinue(text[end])))
        {
          return true;
        }
      }

      return false;
    }

    FileEntry const* fileOf(SourceManager const& sources, Decl const& declaration)
    {
      return sources.getFileEntryForID(sources.getFileID(sources.getExpansionLoc(declaration.getLocation())));
    }

    std::string pathOf(SourceManager const& sources, Decl const& declaration)
    {
      auto const file = sources.getFileID(sources.getExpansionLoc(declaration.getLocation()));
      return sources.getFileEntryRefForID(file)->getName().str();
    }

    // The header that a forward declaration of the class would replace, or null.
    FileEntry const* findReplaceableHeader(CXXRecordDecl const& record,
                                           SourceManager const& sources,
                                           IncludeGraph const& includes)
    {
      auto const* definition = record.getDefinition();
      auto const* mainFile = sources.getFileEntryForID(sources.getMainFileID());

      if (definition == nullptr || definition->getLocation().isInvalid() || record.getDeclContext()->isRecord() ||
          record.isInAnonymousNamespace() || isa<ClassTemplateSpecializationDecl>(record) ||
          record.getDescribedClassTemplate() != nullptr || sources.isInSystemHeader(definition->getLocation()) ||
          llvm::any_of(record.redecls(),
                       [&](TagDecl const* redeclaration) { return fileOf(sources, *redeclaration) == mainFile; }))
      {
        return nullptr;
      }

      auto const* file = fileOf(sources, *definition);
      return includes.hasInclude(mainFile, file) ? file : nullptr;
    }

    using ClassesByFile = llvm::MapVector<FileEntry const*, SmallVector<CXXRecordDecl const*, 2>>;

    // What goes wrong if forward declarations replace the text of the files. Nothing if Clang cannot tell.
    std::optional<std::vector<std::string>> findProblems(ASTContext& context,
                                                         ClassesByFile const& classes,
                                                         ArrayRef<FileEntry const*> files)
    {
      auto const& sources = context.getSourceManager();
      auto replaced = Replaced{};
      auto replacements = std::vector<FileReplacement>{};

      for (auto const* file : files)
      {
        auto& replacement = replacements.emplace_back();
        auto const& records = classes.find(file)->second;
        replacement.path = pathOf(sources, *records.front()->getDefinition());
        replaced.files.push_back(replacement.path);

        for (auto const* record : records)
        {
          replaced.classNames.push_back(qualifiedName(*record));
          replacement.text += forwardDeclaration(*record);
        }
      }

      auto* sema = semaFor(context);

      if (sema == nullptr)
      {
        return std::nullopt;
      }

      auto problems = std::vector<std::string>{};
      auto optErrors = compileVariant(
        context,
        replacements,
        [&](Sema& variant)
        {
          auto const compare = [&](Extent extent)
          {
            llvm::append_range(
              problems,
              findDifferences(takeSnapshot(*sema, replaced, extent), takeSnapshot(variant, replaced, extent)));
          };
          compare(Extent::MainFile);
          llvm::append_range(problems, findIncompleteElements(variant.getASTContext(), replaced.classNames));

          // The other files take longer, so look at them last.
          if (problems.empty())
          {
            compare(Extent::AllFiles);
          }
        });

      if (!optErrors)
      {
        return std::nullopt;
      }

      llvm::append_range(problems, *optErrors);
      return problems;
    }

    // How a problem names a class, from the clearest to the vaguest. The first line of a problem names its cause, if
    // anything does. It can omit the namespaces, and then other lines often have them. Another declaration from the
    // file of the class counts like the class.
    enum class Relevance : std::uint8_t
    {
      QualifiedCause,
      Cause,
      UnqualifiedCause,
      QualifiedDetail,
      UnqualifiedDetail,
      None,
    };

    Relevance findRelevance(StringRef problem, CXXRecordDecl const& record)
    {
      auto const cause = problem.split('\n').first;
      auto const name = qualifiedName(record);

      if (containsWord(cause, name))
      {
        return Relevance::QualifiedCause;
      }

      auto const path = pathOf(record.getASTContext().getSourceManager(), *record.getDefinition());
      bool const isQualified = containsWord(problem, name) || problem.contains(path);

      if (containsWord(cause, record.getName()))
      {
        return isQualified ? Relevance::Cause : Relevance::UnqualifiedCause;
      }

      if (isQualified)
      {
        return Relevance::QualifiedDetail;
      }

      return containsWord(problem, record.getName()) ? Relevance::UnqualifiedDetail : Relevance::None;
    }

    using FileSet = llvm::SmallPtrSet<FileEntry const*, 8>;

    // For each problem, the files with the classes that it names most clearly. If this is certain for one problem, the
    // next attempt can tell about the others.
    FileSet findBlamedFiles(ArrayRef<std::string> problems,
                            ClassesByFile const& classes,
                            ArrayRef<FileEntry const*> files)
    {
      auto certain = FileSet{};
      auto possible = FileSet{};

      for (auto const& problem : problems)
      {
        auto best = Relevance::None;
        auto named = FileSet{};

        for (auto const* file : files)
        {
          for (auto const* record : classes.find(file)->second)
          {
            if (auto const relevance = findRelevance(problem, *record); relevance < best)
            {
              best = relevance;
              named.clear();
              named.insert(file);
            }
            else if (relevance == best && best != Relevance::None)
            {
              named.insert(file);
            }
          }
        }

        bool const isUnqualified = best == Relevance::UnqualifiedCause || best == Relevance::UnqualifiedDetail;
        (isUnqualified && named.size() > 1 ? possible : certain).insert_range(named);
      }

      return certain.empty() ? possible : certain;
    }

    // Drops the files that forward declarations cannot replace. Whether the compiler has confirmed the others.
    bool tryReplacing(ASTContext& context,
                      ClassesByFile const& classes,
                      IncludeGraph const& includes,
                      SmallVectorImpl<FileEntry const*>& files)
    {
      auto const& sources = context.getSourceManager();

      for (std::int32_t attempt = 0; attempt < kMaxCompilations; ++attempt)
      {
        includes.removeNeeded(sources.getFileEntryForID(sources.getMainFileID()), files);
        auto const optProblems = files.empty() ? std::nullopt : findProblems(context, classes, files);

        if (!optProblems || optProblems->empty())
        {
          return optProblems.has_value();
        }

        if (auto const blamed = findBlamedFiles(*optProblems, classes, files); !blamed.empty())
        {
          llvm::erase_if(files, [&](FileEntry const* file) { return blamed.contains(file); });
        }
        // Something else is missing that one of the files supplies.
        else
        {
          files.truncate(files.size() / 2);
        }
      }

      return false;
    }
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
    _includes.observe(sources, *preprocessor);
  }

  void StrictForwardDeclarationCheck::check(MatchFinder::MatchResult const& result)
  {
    _context = result.Context;
  }

  // The compiler is reentrant only after it has finished the translation unit.
  void StrictForwardDeclarationCheck::onEndOfTranslationUnit()
  {
    if (_context != nullptr)
    {
      examine(*_context);
    }

    _context = nullptr;
    _includes.clear();
  }

  void StrictForwardDeclarationCheck::examine(ASTContext& context)
  {
    auto const& sources = context.getSourceManager();

    if (!isHeaderName(sources.getFilename(sources.getLocForStartOfFile(sources.getMainFileID()))))
    {
      return;
    }

    auto visitor = MainFileVisitor{sources, _customSmartPointerNames};
    visitor.TraverseAST(context);
    auto classes = ClassesByFile{};
    auto headerFor = llvm::DenseMap<Decl const*, FileEntry const*>{};

    for (auto const& suggestion : visitor.getSuggestions())
    {
      auto const* record = suggestion.record->getCanonicalDecl();

      if (headerFor.contains(record))
      {
        continue;
      }

      if (auto const* file = findReplaceableHeader(*suggestion.record, sources, _includes); file != nullptr)
      {
        headerFor.insert({record, file});
        classes[file].push_back(record);
      }
    }

    auto const* mainFile = sources.getFileEntryForID(sources.getMainFileID());

    for (auto const& [declaration, files] : visitor.getMentions())
    {
      if (!headerFor.contains(declaration))
      {
        _includes.addNeed(mainFile, files);
      }
    }

    for (auto const* record : visitor.getCompleteClasses())
    {
      if (auto const* file = headerFor.lookup(record); file != nullptr)
      {
        _includes.addNeed(mainFile, file);
      }
    }

    auto files = SmallVector<FileEntry const*, 8>{llvm::make_first_range(classes)};

    if (!tryReplacing(context, classes, _includes, files))
    {
      return;
    }

    for (auto const& [declaration, record] : visitor.getSuggestions())
    {
      if (llvm::is_contained(files, headerFor.lookup(record->getCanonicalDecl())))
      {
        diag(declaration->getLocation(), "use forward declaration instead of including the header for %1 '%0'")
          << qualifiedName(*record) << record->getKindName();
      }
    }
  }
} // namespace clang::tidy::aobus
