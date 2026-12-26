// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "CompletenessWatcher.h"

#include "ExpressionSorter.h"
#include "SourceVariant.h"
#include "analysis/ClassFinder.h"
#include "analysis/Declarations.h"
#include "analysis/SemaQuery.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <clang/Sema/Sema.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/MapVector.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/ADT/SmallVector.h>

namespace clang::tidy::aobus
{
  namespace
  {
    // Finds the functions and variables that code names, also in templates and in constraints.
    //
    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    class ReferenceVisitor final : public RecursiveASTVisitor<ReferenceVisitor>
    {
    public:
      using References = llvm::MapVector<ValueDecl*, SourceLocation>;

      References const& getReferences() const { return _references; }

      // The base class omits the condition of explicit.
      bool VisitFunctionDecl(FunctionDecl* function)
      {
        return TraverseStmt(ExplicitSpecifier::getFromDecl(function).getExpr());
      }

      bool VisitDeclRefExpr(DeclRefExpr* reference)
      {
        _references.insert({reference->getDecl(), reference->getExprLoc()});
        return true;
      }

      bool VisitMemberExpr(MemberExpr* member)
      {
        _references.insert({member->getMemberDecl(), member->getExprLoc()});
        return true;
      }

      bool VisitCXXConstructExpr(CXXConstructExpr* construct)
      {
        _references.insert({construct->getConstructor(), construct->getExprLoc()});
        return true;
      }

    private:
      References _references;
    };

    // A comparison of both programs shows what these select. In a class or a variable, another choice can stay hidden,
    // such as the condition of explicit. A requirement has no declaration of its own.
    bool isVisible(Sema::CodeSynthesisContext const& context)
    {
      return context.Entity == nullptr || isFromStd(*context.Entity) ||
             isa<FunctionDecl, FunctionTemplateDecl, ConceptDecl>(context.Entity);
    }

    bool isFunctionBody(Sema::CodeSynthesisContext const& context)
    {
      return context.Kind == Sema::CodeSynthesisContext::TemplateInstantiation &&
             isa_and_present<FunctionDecl>(context.Entity);
    }
  } // namespace

  void CompletenessWatcher::watch(Decl const& declaration)
  {
    if (auto const* space = dyn_cast<NamespaceDecl>(&declaration); space != nullptr)
    {
      llvm::for_each(space->decls(), [this](Decl const* member) { watch(*member); });
    }
    else if (auto const* record = dyn_cast<CXXRecordDecl>(&declaration); record != nullptr && !record->hasDefinition())
    {
      auto const& sources = _sema.getSourceManager();
      auto const [file, offset] = sources.getDecomposedExpansionLoc(record->getLocation());

      if (sources.getFileEntryForID(file) == &_file && offset >= _replacement.declarationOffset &&
          offset - _replacement.declarationOffset < _replacement.declarationLength)
      {
        _classes.insert(record->getCanonicalDecl());
      }

      // Clang can ask about a later redeclaration outside the generated range.
      record->setHasExternalLexicalStorage(isWatched(*record));
    }
  }

  void CompletenessWatcher::finish()
  {
    auto const& sources = _sema.getSourceManager();
    auto references = ReferenceVisitor{};
    auto ordinaryPlaces = llvm::DenseSet<SourceLocation>{};
    auto const addPlace = [&](SourceLocation place) { ordinaryPlaces.insert(place); };
    auto const ignoreExpression = [](Expr const& /*expression*/) {};
    auto sorter = ExpressionSorter{{
      .onDecidingExpression = ignoreExpression,
      .onOrdinaryPlace = addPlace,
      .shouldVisitTemplates = false,
    }};

    for (auto* declaration : _sema.getASTContext().getTranslationUnitDecl()->decls())
    {
      if (sources.isInMainFile(sources.getExpansionLoc(declaration->getLocation())))
      {
        references.TraverseDecl(declaration);
        sorter.TraverseDecl(declaration);
      }
    }

    _triggers.remove_if([&](SourceLocation trigger) { return ordinaryPlaces.contains(trigger); });
    _isAskingForUsers = true;
    auto const scope = FileScope{_sema};

    for (auto const& [declaration, location] : references.getReferences())
    {
      instantiate(*declaration, location);
    }
  }

  bool CompletenessWatcher::containsWatchedClass(ValueDecl const& declaration) const
  {
    bool isNamed = false;
    auto const find = [&](CXXRecordDecl const& record, bool /*isPointee*/) { isNamed = isNamed || isWatched(record); };
    auto finder = ClassFinder{find};
    forEachTypeArgument(declaration, [&](QualType type) { finder.visit(type); });
    return isNamed;
  }

  void CompletenessWatcher::instantiate(ValueDecl& declaration, SourceLocation location)
  {
    if (auto* function = dyn_cast<FunctionDecl>(&declaration);
        function != nullptr && function->isTemplateInstantiation() && !function->isDefined() &&
        containsWatchedClass(*function))
    {
      _sema.InstantiateFunctionDefinition(location, function, true, false, true);
    }
    else if (auto* variable = dyn_cast<VarDecl>(&declaration);
             variable != nullptr && isTemplateInstantiation(variable->getTemplateSpecializationKind()) &&
             !variable->hasInit() && containsWatchedClass(*variable))
    {
      _sema.InstantiateVariableDefinition(location, variable, true, false, true);
    }
  }

  void CompletenessWatcher::CompleteType(TagDecl* tag)
  {
    auto const* record = dyn_cast<CXXRecordDecl>(tag);

    if (bool const isQuiet =
          _sema.isSFINAEContext() || _sema.isUnevaluatedContext() || _sema.isConstantEvaluatedContext();
        record == nullptr || !isWatched(*record) || !isQuiet)
    {
      return;
    }

    auto trigger = SourceLocation{};

    // Only one of both programs has what users would instantiate.
    if (auto const& contexts = _sema.CodeSynthesisContexts; !_isAskingForUsers && llvm::all_of(contexts, isVisible))
    {
      // Clang resolves any overloaded call as if it did not evaluate it.
      if (contexts.empty()
            ? !_sema.isSFINAEContext()
            : isFunctionBody(contexts.front()) || (isFunctionBody(contexts.back()) && !_sema.isSFINAEContext()))
      {
        return;
      }

      trigger = contexts.empty() ? SourceLocation{} : contexts.front().PointOfInstantiation;
    }

    _triggers.insert(trigger);
  }

  bool CompletenessWatcher::isWatched(CXXRecordDecl const& record) const
  {
    return _classes.contains(record.getCanonicalDecl());
  }
} // namespace clang::tidy::aobus
