// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "RedundantNamespaceQualificationCheck.h"

#include "analysis/SourceLocations.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Attr.h>
#include <clang/AST/CXXInheritance.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclFriend.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/DeclarationName.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/ExprConcepts.h>
#include <clang/AST/NestedNameSpecifier.h> // NOLINT(misc-include-cleaner) -- inline location accessors
#include <clang/AST/NestedNameSpecifierBase.h>
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/StmtCXX.h>
#include <clang/AST/TemplateName.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersInternal.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <clang/Lex/Lexer.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/TypeSwitch.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  // Function scopes have no lookup table, and the directives in them belong to no context.
  class BlockScopeNames final
  {
  public:
    struct Names final
    {
      llvm::DenseMap<DeclarationName, SmallVector<NamedDecl const*, 1>> declarations;
      llvm::DenseMap<DeclarationName, SmallVector<EnumDecl const*, 1>> enumerations;
    };

    struct Directive final
    {
      UsingDirectiveDecl const* declaration;
      SourceLocation scopeEnd;
    };

    Names const& find(DeclContext const* context)
    {
      auto const [entry, inserted] = _names.try_emplace(context);

      if (inserted)
      {
        for (auto const* declaration : context->decls())
        {
          if (auto const* named = dyn_cast<NamedDecl>(declaration); named != nullptr && named->getDeclName())
          {
            entry->second.declarations[named->getDeclName()].push_back(named);
          }

          if (auto const* enumeration = dyn_cast<EnumDecl>(declaration);
              enumeration != nullptr && !enumeration->isScoped())
          {
            for (auto const* enumerator : enumeration->enumerators())
            {
              entry->second.enumerations[enumerator->getDeclName()].push_back(enumeration);
            }
          }
        }
      }

      return entry->second;
    }

    // Directives arrive in source order, before the uses that follow them.
    void addDirective(UsingDirectiveDecl const* declaration,
                      SourceLocation scopeEnd,
                      SourceManager const& sourceManager)
    {
      dropEndedDirectives(declaration->getBeginLoc(), sourceManager);
      _directives.push_back({.declaration = declaration, .scopeEnd = scopeEnd});
    }

    llvm::ArrayRef<Directive> directives(SourceLocation useLocation, SourceManager const& sourceManager)
    {
      dropEndedDirectives(useLocation, sourceManager);
      return _directives;
    }

  private:
    void dropEndedDirectives(SourceLocation location, SourceManager const& sourceManager)
    {
      while (!_directives.empty() &&
             sourceManager.isBeforeInTranslationUnit(
               sourceManager.getExpansionLoc(_directives.back().scopeEnd), sourceManager.getExpansionLoc(location)))
      {
        _directives.pop_back();
      }
    }

    llvm::DenseMap<DeclContext const*, Names> _names;
    SmallVector<Directive, 4> _directives;
  };

  namespace
  {
    bool hasInstantiatedSource(Decl const* declaration);

    bool isSourceLocusBeforeUse(SourceLocation locus, SourceLocation useLocation, SourceManager const& sourceManager)
    {
      // Only exclude a possible shadow when we can establish that it comes later.
      return locus.isInvalid() || locus.isMacroID() || !sourceManager.isWrittenInSameFile(locus, useLocation) ||
             sourceManager.isBeforeInTranslationUnit(locus, useLocation);
    }

    bool isUseWithinFunctionBody(Decl const* declaration,
                                 SourceLocation useLocation,
                                 SourceManager const& sourceManager)
    {
      auto const* function = dyn_cast_or_null<FunctionDecl>(declaration);

      if (function == nullptr || !function->doesThisDeclarationHaveABody() || function->getBody() == nullptr)
      {
        return false;
      }

      auto const range = function->getBody()->getSourceRange();
      return range.isValid() && !range.getBegin().isMacroID() && !range.getEnd().isMacroID() &&
             sourceManager.isWrittenInSameFile(range.getBegin(), useLocation) &&
             sourceManager.isWrittenInSameFile(range.getEnd(), useLocation) &&
             sourceManager.isPointWithin(useLocation, range.getBegin(), range.getEnd());
    }

    bool hasFunctionBodyLookupOwners(DeclContext const* context,
                                     SourceLocation useLocation,
                                     SourceManager const& sourceManager)
    {
      if (!isa_and_nonnull<FunctionDecl>(context))
      {
        return false;
      }

      for (auto const* current = context; current != nullptr; current = current->getParent())
      {
        auto const* function = dyn_cast<FunctionDecl>(current);

        if (function == nullptr)
        {
          continue;
        }

        // Lambda semantic parents can skip signature and template owners,
        // even inside an ordinary function. Recover their written ancestry.
        if (auto const* method = dyn_cast<CXXMethodDecl>(function);
            (method != nullptr && method->getParent()->isLambda()) ||
            !isUseWithinFunctionBody(function, useLocation, sourceManager))
        {
          return false;
        }
      }

      return true;
    }

    bool canAffectLookup(NamedDecl const& declaration, bool hasSurvivingQualifier)
    {
      // In q::Outer::Inner, removing q:: still leaves Outer before '::'.
      // A local value named Outer cannot hide a type in that position.
      if (!hasSurvivingQualifier)
      {
        return true;
      }

      if (auto const* shadow = dyn_cast<UsingShadowDecl>(&declaration); shadow != nullptr)
      {
        return canAffectLookup(*shadow->getTargetDecl(), true);
      }

      if (isa<NamespaceDecl, NamespaceAliasDecl, TypeDecl, UnresolvedUsingTypenameDecl>(declaration))
      {
        return true;
      }

      if (auto const* templateDeclaration = dyn_cast<TemplateDecl>(&declaration);
          templateDeclaration != nullptr && templateDeclaration->getTemplatedDecl() != nullptr)
      {
        return isa<TypeDecl>(templateDeclaration->getTemplatedDecl());
      }

      return isa<TemplateTemplateParmDecl, UsingDecl>(declaration);
    }

    bool canHideTemplateParameterAt(NamedDecl const& declaration,
                                    DeclarationName name,
                                    SourceLocation useLocation,
                                    SourceManager const& sourceManager,
                                    bool hasSurvivingQualifier)
    {
      return declaration.getDeclName() == name && canAffectLookup(declaration, hasSurvivingQualifier) &&
             isSourceLocusBeforeUse(declaration.getSourceRange().getEnd(), useLocation, sourceManager);
    }

    bool canHideFunctionParameterAt(ParmVarDecl const& declaration,
                                    DeclarationName name,
                                    SourceLocation useLocation,
                                    SourceManager const& sourceManager,
                                    bool hasSurvivingQualifier)
    {
      // A normal parameter becomes visible after its complete declarator, before
      // its default argument. ParmVarDecl::getSourceRange includes that default.
      return declaration.getDeclName() == name && !hasSurvivingQualifier &&
             isSourceLocusBeforeUse(declaration.DeclaratorDecl::getSourceRange().getEnd(), useLocation, sourceManager);
    }

    bool hasShadowingFunctionParameter(Decl const* declaration,
                                       DeclarationName name,
                                       SourceLocation useLocation,
                                       SourceManager const& sourceManager,
                                       bool hasSurvivingQualifier)
    {
      auto const* function = dyn_cast_or_null<FunctionDecl>(declaration);
      return function != nullptr &&
             std::ranges::any_of(function->parameters(),
                                 [name, useLocation, &sourceManager, hasSurvivingQualifier](auto const* parameter)
                                 {
                                   return canHideFunctionParameterAt(
                                     *parameter, name, useLocation, sourceManager, hasSurvivingQualifier);
                                 });
    }

    bool canHideEnumeratorAt(EnumConstantDecl const& declaration,
                             DeclarationName name,
                             SourceLocation useLocation,
                             SourceManager const& sourceManager,
                             bool hasSurvivingQualifier)
    {
      return declaration.getDeclName() == name && !hasSurvivingQualifier &&
             isSourceLocusBeforeUse(declaration.getSourceRange().getEnd(), useLocation, sourceManager);
    }

    // One query per written use. The nearest declarations identify candidate
    // namespace prefixes; the full parent paths recover lexical scopes that
    // DeclContext alone can miss, such as a local enum's enclosing block.
    class SourceQuery final
    {
    public:
      using VisitStates = llvm::SmallDenseMap<DynTypedNode, bool, 16>;

      SourceQuery(ASTContext& context, DynTypedNode const& rootNode)
        : _context{context}, _sourceManager{context.getSourceManager()}, _rootNode{rootNode}
      {
      }

      bool hasNearestRequiresExpression() const { return _nearestHasRequiresExpression; }

      // The member access or function types between the use and its nearest declaration.
      Expr const* memberAccess() const { return _memberAccess; }
      llvm::ArrayRef<FunctionTypeLoc> functionTypes() const { return _functionTypes; }

      std::optional<SmallVector<Decl const*, 8>> sourceDeclarations(DynTypedNode const& node,
                                                                    bool nearestOnly,
                                                                    DeclarationName unqualifiedName = {},
                                                                    SourceLocation useLocation = {})
      {
        // Spelled-only matching avoids repeated callbacks, but source-owner
        // recovery needs wrappers such as a generic lambda's outer initializer.
        auto const traversal = TraversalKindScope{_context, TK_AsIs};
        auto declarations = SmallVector<Decl const*, 8>{};
        auto visited = VisitStates{};

        if (nearestOnly)
        {
          _fullSourceReady = false;
          _nearestHasRequiresExpression = false;
          _memberAccess = nullptr;
          _functionTypes.clear();
        }

        _sourceScopes.clear();

        bool const foundSource =
          tryVisitSourceNode(node, nearestOnly, unqualifiedName, useLocation, declarations, visited) &&
          !declarations.empty();

        if (!nearestOnly)
        {
          _fullSourceReady = true;
          _fullSourceValid = foundSource;
        }

        if (!foundSource)
        {
          return std::nullopt;
        }

        return declarations;
      }

      bool hasActiveLocalEnumerator(EnumDecl const& enumeration,
                                    DeclarationName name,
                                    SourceLocation useLocation,
                                    bool hasSurvivingQualifier)
      {
        if (hasSurvivingQualifier || enumeration.isScoped() ||
            !std::ranges::any_of(
              enumeration.enumerators(),
              [name, useLocation, this](auto const* enumerator)
              { return canHideEnumeratorAt(*enumerator, name, useLocation, _sourceManager, false); }))
        {
          return false;
        }

        return !hasCompleteSourceAncestry(name, useLocation) || isLocalEnumScopeActive(enumeration);
      }

    private:
      bool isSupportedSourceNode(DynTypedNode const& node) const
      {
        return node.get<Decl>() != nullptr || node.get<Stmt>() != nullptr || node.get<TypeLoc>() != nullptr ||
               node.get<NestedNameSpecifierLoc>() != nullptr || node.get<CXXCtorInitializer>() != nullptr ||
               node.get<Attr>() != nullptr;
      }

      bool isReusedDefaultEdge(DynTypedNode const& node) const
      {
        // These edges reuse declaration-site expressions at callers. They do
        // not introduce another lexical lookup scope for the written name.
        return node.get<CXXDefaultArgExpr>() != nullptr || node.get<CXXDefaultInitExpr>() != nullptr;
      }

      void recordSourceNode(DynTypedNode const& node, SourceLocation useLocation)
      {
        if (auto const* statement = node.get<Stmt>();
            statement != nullptr && isa<CompoundStmt, IfStmt, SwitchStmt, ForStmt, CXXForRangeStmt>(statement) &&
            isUseWithinSourceRange(statement->getSourceRange(), useLocation))
        {
          _sourceScopes.insert(statement);
        }
      }

      bool isUseWithinSourceRange(SourceRange range, SourceLocation useLocation) const
      {
        auto const begin = range.getBegin();
        auto const end = range.getEnd();
        return begin.isInvalid() || end.isInvalid() || begin.isMacroID() || end.isMacroID() ||
               !_sourceManager.isWrittenInSameFile(begin, useLocation) ||
               !_sourceManager.isWrittenInSameFile(end, useLocation) ||
               _sourceManager.isPointWithin(useLocation, begin, end);
      }

      void recordNearestNode(DynTypedNode const& node)
      {
        _nearestHasRequiresExpression |= node.get<RequiresExpr>() != nullptr;

        if (auto const* type = node.get<TypeLoc>(); type != nullptr)
        {
          if (auto const functionType = type->getAs<FunctionTypeLoc>(); !functionType.isNull())
          {
            _functionTypes.push_back(functionType);
          }
        }

        if (auto const* qualifier = node.get<NestedNameSpecifierLoc>(); qualifier != nullptr)
        {
          for (auto const& parent : _context.getParents(node))
          {
            if (auto const* expression = parent.get<Expr>();
                isa_and_nonnull<MemberExpr, UnresolvedMemberExpr, CXXDependentScopeMemberExpr, CXXPseudoDestructorExpr>(
                  expression))
            {
              _memberAccess = expression;
            }
          }
        }
      }

      // Until a function owns it, a parameter in a function type belongs to the translation unit.
      static bool isFunctionTypeParameter(Decl const* declaration)
      {
        return isa<ParmVarDecl>(declaration) && isa<TranslationUnitDecl>(declaration->getDeclContext());
      }

      bool hasShadowingRequiresParameter(DynTypedNode const& node,
                                         DeclarationName name,
                                         SourceLocation useLocation) const
      {
        auto const* requirement = node.get<RequiresExpr>();
        return requirement != nullptr && !name.isEmpty() &&
               std::ranges::any_of(
                 requirement->getLocalParameters(),
                 [name, useLocation, this](auto const* parameter)
                 { return canHideFunctionParameterAt(*parameter, name, useLocation, _sourceManager, false); });
      }

      bool tryVisitSourceNode(DynTypedNode const& node,
                              bool nearestOnly,
                              DeclarationName unqualifiedName,
                              SourceLocation useLocation,
                              SmallVector<Decl const*, 8>& declarations,
                              VisitStates& visited)
      {
        if (isReusedDefaultEdge(node))
        {
          return true;
        }

        if (!isSupportedSourceNode(node))
        {
          return false;
        }

        // false denotes an active path; true denotes a completed node. Do not
        // retain a DenseMap iterator while recursive insertion can rehash it.
        if (auto const [entry, inserted] = visited.try_emplace(node, false); !inserted)
        {
          return entry->second;
        }

        auto const* declaration = node.get<Decl>();

        if (declaration != nullptr && isInstantiationCopy(declaration))
        {
          visited[node] = true;
          return true;
        }

        if (nearestOnly)
        {
          recordNearestNode(node);
        }
        else
        {
          recordSourceNode(node, useLocation);

          if (hasShadowingRequiresParameter(node, unqualifiedName, useLocation))
          {
            return false;
          }
        }

        if (declaration != nullptr && !(nearestOnly && isFunctionTypeParameter(declaration)))
        {
          declarations.push_back(declaration);

          if (nearestOnly)
          {
            visited[node] = true;
            return true;
          }

          if (isa<NamespaceDecl, TranslationUnitDecl>(declaration))
          {
            visited[node] = true;
            return true;
          }
        }

        auto const parents = _context.getParents(node);

        if (parents.empty())
        {
          return false;
        }

        for (auto const& parent : parents)
        {
          if (!tryVisitSourceNode(parent, nearestOnly, unqualifiedName, useLocation, declarations, visited))
          {
            return false;
          }
        }

        visited[node] = true;
        return true;
      }

      bool hasCompleteSourceAncestry(DeclarationName name, SourceLocation useLocation)
      {
        if (!_fullSourceReady && !sourceDeclarations(_rootNode, false, name, useLocation))
        {
          return false;
        }

        return _fullSourceValid;
      }

      bool hasInstantiatedOwner(DeclContext const* context)
      {
        if (context == nullptr)
        {
          return false;
        }

        if (auto const found = _instantiatedOwners.find(context); found != _instantiatedOwners.end())
        {
          return found->second;
        }

        bool const instantiated =
          hasInstantiatedSource(Decl::castFromDeclContext(context)) || hasInstantiatedOwner(context->getParent());
        _instantiatedOwners.try_emplace(context, instantiated);
        return instantiated;
      }

      bool isInstantiationCopy(Decl const* declaration)
      {
        return hasInstantiatedSource(declaration) || hasInstantiatedOwner(declaration->getDeclContext());
      }

      bool isLocalEnumScopeActive(EnumDecl const& declaration)
      {
        auto const traversal = TraversalKindScope{_context, TK_AsIs};
        auto const parents = _context.getParents(declaration);

        if (parents.size() != 1)
        {
          return true;
        }

        auto const* declarationStatement = parents[0].get<DeclStmt>();

        if (declarationStatement == nullptr)
        {
          return true;
        }

        auto const scopes = _context.getParents(*declarationStatement);

        if (scopes.size() != 1)
        {
          return true;
        }

        auto const* scope = scopes[0].get<Stmt>();

        if (scope == nullptr || !isa<CompoundStmt, IfStmt, SwitchStmt, ForStmt, CXXForRangeStmt>(scope))
        {
          return true;
        }

        return _sourceScopes.contains(scope);
      }

      ASTContext& _context;
      SourceManager const& _sourceManager;
      llvm::SmallDenseMap<DeclContext const*, bool, 8> _instantiatedOwners;
      llvm::SmallPtrSet<Stmt const*, 16> _sourceScopes;
      DynTypedNode _rootNode;
      Expr const* _memberAccess = nullptr;
      SmallVector<FunctionTypeLoc, 1> _functionTypes;
      bool _fullSourceReady{false};
      bool _fullSourceValid{false};
      bool _nearestHasRequiresExpression{false};
    };

    NamespaceDecl const* namespaceDecl(NestedNameSpecifierLoc const& specLocItem)
    {
      auto const spec = specLocItem.getNestedNameSpecifier();

      if (!spec || spec.getKind() != NestedNameSpecifier::Kind::Namespace)
      {
        return nullptr;
      }

      auto const* namespaceBase = spec.getAsNamespaceAndPrefix().Namespace;
      return namespaceBase != nullptr ? namespaceBase->getNamespace() : nullptr;
    }

    bool isWrittenBefore(SourceLocation location, SourceLocation other, SourceManager const& sourceManager)
    {
      return sourceManager.isBeforeInTranslationUnit(
        sourceManager.getExpansionLoc(location), sourceManager.getExpansionLoc(other));
    }

    SourceLocation endOfDeclaredName(Decl const* declaration)
    {
      ASTTemplateArgumentListInfo const* arguments = nullptr;

      if (auto const* function = dyn_cast<FunctionDecl>(declaration); function != nullptr)
      {
        arguments = function->getTemplateSpecializationArgsAsWritten();

        if (arguments == nullptr)
        {
          return function->getNameInfo().getEndLoc();
        }
      }
      else if (auto const* record = dyn_cast<ClassTemplateSpecializationDecl>(declaration); record != nullptr)
      {
        arguments = record->getTemplateArgsAsWritten();
      }
      else if (auto const* variable = dyn_cast<VarTemplateSpecializationDecl>(declaration); variable != nullptr)
      {
        arguments = variable->getTemplateArgsAsWritten();
      }

      return arguments != nullptr ? arguments->getRAngleLoc() : declaration->getLocation();
    }

    // Names up to the end of the declared name are looked up where the
    // declaration is written; later names, where the entity belongs.
    DeclContext const* enclosingLookupContext(Decl const* declaration,
                                              SourceLocation useLocation,
                                              SourceManager const& sourceManager)
    {
      if (auto const* named = dyn_cast<NamedDecl>(declaration);
          declaration->isLocalExternDecl() ||
          (named != nullptr && !isWrittenBefore(endOfDeclaredName(named), useLocation, sourceManager)))
      {
        return declaration->getLexicalDeclContext();
      }

      auto const* context = dyn_cast<DeclContext>(declaration);
      return context != nullptr ? context->getLookupParent() : declaration->getDeclContext();
    }

    struct LookupScope final
    {
      DeclContext const* context;
      // The base clause and the parts before it do not see the class members.
      bool hasMembers;
    };

    using LookupScopes = SmallVector<LookupScope, 8>;

    LookupScopes lookupScopes(Decl const* declaration, SourceLocation useLocation, SourceManager const& sourceManager)
    {
      auto scopes = LookupScopes{};
      auto const* context = dyn_cast<DeclContext>(declaration);

      if (context == nullptr)
      {
        context = enclosingLookupContext(declaration, useLocation, sourceManager);
      }

      while (context != nullptr)
      {
        auto const* tag = dyn_cast<TagDecl>(context);
        bool const hasMembers =
          tag == nullptr || (tag->getBraceRange().isValid() &&
                             isWrittenBefore(tag->getBraceRange().getBegin(), useLocation, sourceManager));
        scopes.push_back({.context = context, .hasMembers = hasMembers});
        context = enclosingLookupContext(Decl::castFromDeclContext(context), useLocation, sourceManager);
      }

      return scopes;
    }

    bool isNamespaceRedundant(NestedNameSpecifierLoc const& specLocItem, LookupScopes const& scopes)
    {
      auto const* ns = namespaceDecl(specLocItem);
      return ns != nullptr &&
             std::ranges::any_of(scopes, [ns](auto const& scope) { return ns->Equals(scope.context); });
    }

    NamedDecl const* referencedTypeDeclaration(Type const* type)
    {
      // Keep source sugar: an imported alias may have a different lookup name
      // from its canonical record, enum, or template declaration.
      if (auto const* imported = dyn_cast<UsingType>(type); imported != nullptr)
      {
        return imported->getDecl();
      }

      if (auto const* alias = dyn_cast<TypedefType>(type); alias != nullptr)
      {
        return alias->getDecl();
      }

      if (auto const* tag = dyn_cast<TagType>(type); tag != nullptr)
      {
        return tag->getDecl();
      }

      auto name = TemplateName{};

      if (auto const* specialization = dyn_cast<TemplateSpecializationType>(type); specialization != nullptr)
      {
        name = specialization->getTemplateName();
      }
      else if (auto const* deduced = dyn_cast<DeducedTemplateSpecializationType>(type); deduced != nullptr)
      {
        name = deduced->getTemplateName();
      }

      if (auto const* imported = name.getAsUsingShadowDecl(); imported != nullptr)
      {
        return imported;
      }

      return name.getAsTemplateDecl();
    }

    NamedDecl const* firstSurvivingDeclaration(DynTypedNode const& node, NestedNameSpecifierLoc const& firstRemaining)
    {
      if (firstRemaining)
      {
        if (auto const spec = firstRemaining.getNestedNameSpecifier();
            spec.getKind() == NestedNameSpecifier::Kind::Namespace)
        {
          // Lookup must use the written alias, not the namespace it names.
          return spec.getAsNamespaceAndPrefix().Namespace;
        }

        auto const typeLoc = firstRemaining.getAsTypeLoc();
        return typeLoc.isNull() ? nullptr : referencedTypeDeclaration(typeLoc.getTypePtr());
      }

      if (auto const* declRef = node.get<DeclRefExpr>(); declRef != nullptr)
      {
        return declRef->getFoundDecl();
      }

      if (auto const* constraint = node.get<ConceptSpecializationExpr>(); constraint != nullptr)
      {
        return constraint->getFoundDecl();
      }

      auto const* type = node.get<TypeLoc>();

      if (type == nullptr)
      {
        return nullptr;
      }

      auto const placeholder = type->getAs<AutoTypeLoc>();
      return placeholder.isNull() ? referencedTypeDeclaration(type->getTypePtr()) : placeholder.getFoundDecl();
    }

    ElaboratedTypeKeyword writtenKeyword(Type const* type)
    {
      return llvm::TypeSwitch<Type const*, ElaboratedTypeKeyword>{type}
        .Case<TypedefType, UsingType, TagType, TemplateSpecializationType, DeducedTemplateSpecializationType>(
          [](auto const* named) { return named->getKeyword(); })
        .Default(ElaboratedTypeKeyword::None);
    }

    // 'typename X' and 'template X' need a qualifier.
    bool needsQualifier(DynTypedNode const& node, NestedNameSpecifierLoc const& firstRemaining)
    {
      auto const hasTemplateKeyword = [](TypeLoc type)
      {
        auto const specialization = type.getAs<TemplateSpecializationTypeLoc>();
        return !specialization.isNull() && specialization.getTemplateKeywordLoc().isValid();
      };

      if (firstRemaining)
      {
        auto const type = firstRemaining.getAsTypeLoc();
        return !type.isNull() && hasTemplateKeyword(type);
      }

      if (auto const* reference = node.get<DeclRefExpr>(); reference != nullptr)
      {
        return reference->hasTemplateKeyword();
      }

      if (auto const* constraint = node.get<ConceptSpecializationExpr>(); constraint != nullptr)
      {
        return constraint->getTemplateKWLoc().isValid();
      }

      auto const* type = node.get<TypeLoc>();
      return type != nullptr &&
             (writtenKeyword(type->getTypePtr()) == ElaboratedTypeKeyword::Typename || hasTemplateKeyword(*type));
    }

    // Whether the name of the base, which each derived class inherits, can be inaccessible in the class.
    bool canHideBaseName(CXXRecordDecl const& record, CXXRecordDecl const* base)
    {
      auto paths = CXXBasePaths{};
      return base != nullptr && base->hasDefinition() && record.isDerivedFrom(base, paths) &&
             llvm::any_of(paths, [](CXXBasePath const& path) { return path.Access != AS_public; });
    }

    // In object.q::Type::member, Type is looked up in the class of object first.
    bool canMemberLookupDiffer(Expr const* access, NamedDecl const* declaration, bool hasSurvivingQualifier)
    {
      auto const* member = dyn_cast<MemberExpr>(access);

      if (member == nullptr)
      {
        return true;
      }

      if (member->isImplicitAccess())
      {
        return false;
      }

      // The access converts the object to the class that declares the member.
      auto const object = member->getBase()->IgnoreImpCasts()->getType();
      auto const type = member->isArrow() ? object->getPointeeType() : object;
      auto const* record = type.isNull() ? nullptr : type->getAsCXXRecordDecl();

      if (record == nullptr || !record->hasDefinition())
      {
        return true;
      }

      auto const* target = dyn_cast<CXXRecordDecl>(declaration);
      auto const findsAnother = [&](CXXRecordDecl const* owner)
      {
        return std::ranges::any_of(
          owner->lookup(declaration->getDeclName()),
          [&](NamedDecl const* found)
          {
            auto const* injected = dyn_cast<CXXRecordDecl>(found);
            auto const* named =
              injected != nullptr && injected->isInjectedClassName() ? cast<Decl>(injected->getDeclContext()) : found;
            return canAffectLookup(*found, hasSurvivingQualifier) &&
                   (target == nullptr || named->getCanonicalDecl() != target->getCanonicalDecl());
          });
      };
      return findsAnother(record) || canHideBaseName(*record, target) ||
             !record->forallBases([&findsAnother](CXXRecordDecl const* base) { return !findsAnother(base); });
    }

    // A using-directive makes names visible in the nearest namespace enclosing
    // both the directive and the nominated namespace. Above the redundant
    // namespace, those names come after the one that lookup already found.
    class DirectiveQuery final
    {
    public:
      DirectiveQuery(DeclarationName name,
                     NamespaceDecl const* redundantNamespace,
                     SourceLocation useLocation,
                     SourceManager const& sourceManager)
        : _name{name}, _redundantNamespace{redundantNamespace}, _useLocation{useLocation}, _sourceManager{sourceManager}
      {
      }

      // Lookup in a namespace also covers its inline namespaces and linkage blocks.
      // Source order filters directives, not direct candidates in the nominated
      // namespace, so a later declaration there can also block a warning.
      bool canReachName(NamespaceDecl const* scope)
      {
        return llvm::any_of(scope->using_directives(),
                            [this](auto const* directive)
                            {
                              return isSourceLocusBeforeUse(directive->getBeginLoc(), _useLocation, _sourceManager) &&
                                     canReachNameThrough(*directive);
                            });
      }

      bool canReachNameThrough(UsingDirectiveDecl const& directive)
      {
        auto const* nominated = directive.getNominatedNamespace();

        if (nominated == nullptr || !_visited.insert(nominated->getCanonicalDecl()).second)
        {
          return false;
        }

        return (!nominated->Equals(_redundantNamespace) && _redundantNamespace->Encloses(nominated) &&
                !nominated->lookup(_name).empty()) ||
               canReachName(nominated);
      }

    private:
      DeclarationName _name;
      NamespaceDecl const* _redundantNamespace;
      SourceLocation _useLocation;
      SourceManager const& _sourceManager;
      llvm::SmallPtrSet<NamespaceDecl const*, 4> _visited;
    };

    bool hasSameNamespaceLookup(NamedDecl const* declaration,
                                NestedNameSpecifierLoc const& lastRedundant,
                                SourceLocation useLocation,
                                SourceManager const& sourceManager)
    {
      auto const* ns = namespaceDecl(lastRedundant);

      if (declaration == nullptr || declaration->getDeclName().isEmpty() || ns == nullptr)
      {
        return false;
      }

      auto const name = declaration->getDeclName();

      // Qualified lookup can stop at a direct declaration while unqualified
      // lookup adds overloads from an active using-directive in this namespace.
      if (DirectiveQuery{name, ns, useLocation, sourceManager}.canReachName(ns))
      {
        return false;
      }

      auto const lookup = ns->lookup(name);
      return std::ranges::any_of(lookup,
                                 [declaration](auto const* candidate)
                                 { return candidate->getCanonicalDecl() == declaration->getCanonicalDecl(); });
    }

    bool hasShadowingTemplateParameter(Decl const* declaration,
                                       DeclarationName name,
                                       SourceLocation useLocation,
                                       SourceManager const& sourceManager,
                                       bool hasSurvivingQualifier)
    {
      if (declaration == nullptr)
      {
        return false;
      }

      auto hasNamedParameter =
        [name, useLocation, &sourceManager, hasSurvivingQualifier](TemplateParameterList const* parameters)
      {
        return parameters != nullptr &&
               std::ranges::any_of(*parameters,
                                   [name, useLocation, &sourceManager, hasSurvivingQualifier](auto const* parameter)
                                   {
                                     return canHideTemplateParameterAt(
                                       *parameter, name, useLocation, sourceManager, hasSurvivingQualifier);
                                   });
      };
      auto const hasOuterParameter = [&hasNamedParameter](auto const* owner)
      {
        if (owner == nullptr)
        {
          return false;
        }

        return std::ranges::any_of(owner->getTemplateParameterLists(), hasNamedParameter);
      };

      auto const hasPatternParameter =
        [declaration, name, useLocation, &sourceManager, hasSurvivingQualifier](auto const* owner)
      {
        if (owner == nullptr)
        {
          return false;
        }

        auto const* pattern = owner->getTemplateInstantiationPattern();

        if (pattern != nullptr)
        {
          if (auto const* definition = pattern->getDefinition(); definition != nullptr)
          {
            pattern = definition;
          }
        }

        return pattern != nullptr && pattern != declaration &&
               hasShadowingTemplateParameter(pattern, name, useLocation, sourceManager, hasSurvivingQualifier);
      };

      auto const* templateDeclaration = dyn_cast<TemplateDecl>(declaration);

      // Concepts and leading requires-clauses are owned by TemplateDecl,
      // rather than the templated declaration or another DeclContext.
      // Out-of-line definitions can rename an enclosing class template's
      // parameters. Instantiated nodes share their source locations but may
      // omit those outer lists, so also inspect the source definition pattern.
      return (templateDeclaration != nullptr &&
              (hasNamedParameter(templateDeclaration->getTemplateParameters()) ||
               hasShadowingTemplateParameter(
                 templateDeclaration->getTemplatedDecl(), name, useLocation, sourceManager, hasSurvivingQualifier))) ||
             hasNamedParameter(declaration->getDescribedTemplateParams()) ||
             hasOuterParameter(dyn_cast<DeclaratorDecl>(declaration)) ||
             hasOuterParameter(dyn_cast<TagDecl>(declaration)) ||
             hasPatternParameter(dyn_cast<FunctionDecl>(declaration)) ||
             hasPatternParameter(dyn_cast<CXXRecordDecl>(declaration)) ||
             hasPatternParameter(dyn_cast<VarDecl>(declaration)) ||
             hasPatternParameter(dyn_cast<EnumDecl>(declaration));
    }

    class LookupShadowQuery final
    {
    public:
      LookupShadowQuery(DeclarationName name,
                        NestedNameSpecifierLoc const& lastRedundant,
                        Decl const* enclosingDeclaration,
                        SourceLocation useLocation,
                        SourceManager const& sourceManager,
                        bool hasSurvivingQualifier,
                        SourceQuery& sourceQuery,
                        BlockScopeNames& blockScopeNames)
        : _name{name}
        , _redundantNamespace{namespaceDecl(lastRedundant)}
        , _enclosingDeclaration{enclosingDeclaration}
        , _useLocation{useLocation}
        , _sourceManager{sourceManager}
        , _hasSurvivingQualifier{hasSurvivingQualifier}
        , _sourceQuery{sourceQuery}
        , _blockScopeNamesPtr{blockScopeNames}
      {
      }

      bool hasShadowingDeclaration(LookupScopes const& scopes)
      {
        if (_name.isEmpty() || _redundantNamespace == nullptr)
        {
          return false;
        }

        // A static member definition's outer lists belong to its VarDecl,
        // which is not itself a DeclContext.
        if (canIntroduceFriendClass(scopes) || canReachBlockScopeDirective() ||
            hasShadowingTemplateParameter(
              _enclosingDeclaration, _name, _useLocation, _sourceManager, _hasSurvivingQualifier))
        {
          return true;
        }

        for (auto const& scope : scopes)
        {
          if (_redundantNamespace->Equals(scope.context))
          {
            break;
          }

          if (hasShadowingTemplateParameter(Decl::castFromDeclContext(scope.context),
                                            _name,
                                            _useLocation,
                                            _sourceManager,
                                            _hasSurvivingQualifier) ||
              (scope.hasMembers && hasShadowingMember(scope.context)))
          {
            return true;
          }
        }

        return false;
      }

    private:
      // Unlike 'friend X;' or 'friend class X<int>;', 'friend class X;'
      // can declare a new class in the innermost enclosing namespace.
      bool canIntroduceFriendClass(LookupScopes const& scopes) const
      {
        auto const* friendship = dyn_cast<FriendDecl>(_enclosingDeclaration);
        auto const* type = friendship != nullptr ? friendship->getFriendType() : nullptr;

        if (_hasSurvivingQualifier || type == nullptr)
        {
          return false;
        }

        auto const record = type->getTypeLoc().getAs<RecordTypeLoc>();
        return !record.isNull() && record.getElaboratedKeywordLoc().isValid() &&
               record.getNonElaboratedBeginLoc() == _useLocation &&
               !_redundantNamespace->Equals(scopes.front().context->getEnclosingNamespaceContext());
      }

      bool canReachBlockScopeDirective() const
      {
        auto query = DirectiveQuery{_name, _redundantNamespace, _useLocation, _sourceManager};
        return std::ranges::any_of(_blockScopeNamesPtr.directives(_useLocation, _sourceManager),
                                   [&query](auto const& directive)
                                   { return query.canReachNameThrough(*directive.declaration); });
      }

      bool hasShadowingMember(DeclContext const* context)
      {
        if (auto const* record = dyn_cast<CXXRecordDecl>(context); record != nullptr)
        {
          return hasRecordShadow(record);
        }

        if (auto const* ns = dyn_cast<NamespaceDecl>(context); ns != nullptr)
        {
          return hasNamespaceShadow(ns);
        }

        // The enclosing namespace or class finds what these blocks declare.
        if (isa<LinkageSpecDecl, ExportDecl>(context))
        {
          return false;
        }

        return hasFunctionScopeShadow(dyn_cast<FunctionDecl>(context)) ||
               hasRequiresScopeShadow(dyn_cast<RequiresExprBodyDecl>(context)) || hasBlockScopeShadow(context);
      }

      bool hasShadowingCapture(CXXRecordDecl const* record) const
      {
        return !_hasSurvivingQualifier && record != nullptr && record->isLambda() &&
               std::ranges::any_of(
                 record->captures(),
                 [this](auto const& capture)
                 { return capture.capturesVariable() && capture.getCapturedVar()->getDeclName() == _name; });
      }

      bool canCandidateHide(NamedDecl const* declaration, DeclContext const* context) const
      {
        if (!canAffectLookup(*declaration, _hasSurvivingQualifier) || isa<ParmVarDecl>(declaration))
        {
          return false;
        }

        if (auto const* enumerator = dyn_cast<EnumConstantDecl>(declaration);
            enumerator != nullptr && isa<EnumDecl>(context))
        {
          return canHideEnumeratorAt(*enumerator, _name, _useLocation, _sourceManager, _hasSurvivingQualifier);
        }

        return true;
      }

      // Class lookup must also agree with lookup in the completed class,
      // even outside a complete-class context ([class.member.lookup]). A
      // later member therefore forbids shortening, not just an earlier one.
      bool hasRecordShadow(CXXRecordDecl const* record) const
      {
        auto const canMemberHide = [this](CXXRecordDecl const* owner)
        {
          return std::ranges::any_of(
            owner->lookup(_name), [this, owner](auto const* member) { return canCandidateHide(member, owner); });
        };

        // This also rejects dependent bases, which can declare any member.
        return hasShadowingCapture(record) ||
               (record->hasDefinition() &&
                (canMemberHide(record) ||
                 !record->forallBases([&canMemberHide](CXXRecordDecl const* base) { return !canMemberHide(base); })));
      }

      bool hasNamespaceShadow(NamespaceDecl const* ns) const
      {
        return DirectiveQuery{_name, _redundantNamespace, _useLocation, _sourceManager}.canReachName(ns) ||
               std::ranges::any_of(ns->lookup(_name),
                                   [this](auto const* declaration)
                                   { return canAffectLookup(*declaration, _hasSurvivingQualifier); });
      }

      bool hasBlockScopeShadow(DeclContext const* context)
      {
        auto const& names = _blockScopeNamesPtr.find(context);

        if (auto const found = names.declarations.find(_name);
            found != names.declarations.end() &&
            std::ranges::any_of(found->second,
                                [this, context](auto const* declaration)
                                { return canCandidateHide(declaration, context); }))
        {
          return true;
        }

        auto const found = names.enumerations.find(_name);
        return found != names.enumerations.end() &&
               std::ranges::any_of(found->second,
                                   [this](auto const* enumeration)
                                   {
                                     return _sourceQuery.hasActiveLocalEnumerator(
                                       *enumeration, _name, _useLocation, _hasSurvivingQualifier);
                                   });
      }

      bool hasFunctionScopeShadow(FunctionDecl const* function) const
      {
        if (function == nullptr)
        {
          return false;
        }

        bool const hasParameter =
          hasShadowingFunctionParameter(function, _name, _useLocation, _sourceManager, _hasSurvivingQualifier);
        auto const* method = dyn_cast<CXXMethodDecl>(function);
        bool const hasCapture =
          method != nullptr && method->getParent()->isLambda() && hasShadowingCapture(method->getParent());
        return hasParameter || hasCapture;
      }

      bool hasRequiresScopeShadow(RequiresExprBodyDecl const* requirement) const
      {
        return requirement != nullptr &&
               std::ranges::any_of(requirement->decls(),
                                   [this](auto const* declaration)
                                   {
                                     auto const* parameter = dyn_cast<ParmVarDecl>(declaration);
                                     return parameter != nullptr &&
                                            canHideFunctionParameterAt(
                                              *parameter, _name, _useLocation, _sourceManager, _hasSurvivingQualifier);
                                   });
      }

      DeclarationName _name;
      NamespaceDecl const* _redundantNamespace;
      Decl const* _enclosingDeclaration;
      SourceLocation _useLocation;
      SourceManager const& _sourceManager;
      bool _hasSurvivingQualifier;
      SourceQuery& _sourceQuery;
      BlockScopeNames& _blockScopeNamesPtr;
    };

    bool hasInstantiatedSource(Decl const* declaration)
    {
      auto const hasPattern = [](auto const* owner)
      {
        // A primary variable template can report itself as its pattern.
        // That is written source, not an instantiation copy.
        auto const* pattern = owner != nullptr ? owner->getTemplateInstantiationPattern() : nullptr;
        return pattern != nullptr && pattern != owner;
      };
      return hasPattern(dyn_cast<FunctionDecl>(declaration)) || hasPattern(dyn_cast<CXXRecordDecl>(declaration)) ||
             hasPattern(dyn_cast<VarDecl>(declaration)) || hasPattern(dyn_cast<EnumDecl>(declaration));
    }

    bool hasNoAssociatedNamespaces(QualType type)
    {
      if (type.isNull())
      {
        return false;
      }

      while (type->isPointerType() || type->isReferenceType() || type->isArrayType())
      {
        type = type->isArrayType() ? QualType{type->getArrayElementTypeNoTypeQual(), 0} : type->getPointeeType();
      }

      return type->isFundamentalType();
    }

    bool hasAssociationFreeArguments(CallExpr const* call,
                                     DeclRefExpr const* reference,
                                     Decl const* enclosingDeclaration,
                                     DeclContext const* currentContext)
    {
      // Explicit template arguments are outside this source-type proof.
      // Substitution must not turn a dependent source argument into a seemingly
      // association-free type at the same location.
      if (reference->hasExplicitTemplateArgs() || call->isInstantiationDependent() ||
          hasInstantiatedSource(enclosingDeclaration))
      {
        return false;
      }

      for (auto const* context = currentContext; context != nullptr; context = context->getParent())
      {
        if (hasInstantiatedSource(Decl::castFromDeclContext(context)))
        {
          return false;
        }
      }

      return std::ranges::all_of(call->arguments(),
                                 [](auto const* argument)
                                 {
                                   // Default arguments do not participate in ADL. Inspect the source
                                   // expression, not the converted formal type: even IgnoreImpCasts
                                   // leaves an implicit conversion-function call returning a builtin.
                                   if (argument->isDefaultArgument())
                                   {
                                     return true;
                                   }

                                   auto const* source = argument->IgnoreImplicitAsWritten();
                                   return !source->isInstantiationDependent() &&
                                          hasNoAssociatedNamespaces(source->getType());
                                 });
    }

    bool hasSafeUnqualifiedFunctionUse(ASTContext& context,
                                       DeclRefExpr const* reference,
                                       Decl const* enclosingDeclaration,
                                       DeclContext const* currentContext)
    {
      Expr const* expression = reference;

      while (true)
      {
        auto const parents = context.getParents(*expression);

        if (parents.size() != 1)
        {
          return false;
        }

        auto const* parent = parents[0].get<Expr>();

        if (auto const* cast = dyn_cast_or_null<ImplicitCastExpr>(parent); cast != nullptr)
        {
          expression = cast;
          continue;
        }

        // Only the callee of a call enables ADL, unless it is parenthesized.
        auto const* call = dyn_cast_or_null<CallExpr>(parent);
        return call == nullptr || call->getCallee() != expression ||
               hasAssociationFreeArguments(call, reference, enclosingDeclaration, currentContext);
      }
    }

    NestedNameSpecifierLoc qualifierLoc(DeclRefExpr const& reference)
    {
      return reference.getQualifierLoc();
    }

    NestedNameSpecifierLoc qualifierLoc(ConceptSpecializationExpr const& constraint)
    {
      return constraint.getNestedNameSpecifierLoc();
    }

    NestedNameSpecifierLoc qualifierLoc(TypeLoc type)
    {
      auto const placeholder = type.getUnqualifiedLoc().getAs<AutoTypeLoc>();
      return placeholder.isNull() ? type.getUnqualifiedLoc().getPrefix() : placeholder.getNestedNameSpecifierLoc();
    }

    NestedNameSpecifierLoc qualifierLoc(DynTypedNode const& node)
    {
      if (auto const* reference = node.get<DeclRefExpr>(); reference != nullptr)
      {
        return qualifierLoc(*reference);
      }

      if (auto const* constraint = node.get<ConceptSpecializationExpr>(); constraint != nullptr)
      {
        return qualifierLoc(*constraint);
      }

      auto const* type = node.get<TypeLoc>();
      return type != nullptr ? qualifierLoc(*type) : NestedNameSpecifierLoc{};
    }

    SmallVector<NestedNameSpecifierLoc, 4> qualifierChain(NestedNameSpecifierLoc current)
    {
      auto chain = SmallVector<NestedNameSpecifierLoc, 4>{};

      while (current)
      {
        chain.push_back(current);
        auto const typeLoc = current.getAsTypeLoc();
        current = typeLoc.isNull() ? current.getAsNamespaceAndPrefix().Prefix : typeLoc.getPrefix();
      }

      return chain;
    }

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4100)
#endif
    // Filter before binding. The qualifier, not the whole type or reference,
    // determines whether the spelling belongs to a macro or system header.
    AST_POLYMORPHIC_MATCHER(hasWrittenQualifier,
                            AST_POLYMORPHIC_SUPPORTED_TYPES(DeclRefExpr, ConceptSpecializationExpr, TypeLoc))
    {
      auto const qualifier = qualifierLoc(Node);

      return qualifier && isUserFileLocation(qualifier.getBeginLoc(), Finder->getASTContext().getSourceManager());
    }

    AST_MATCHER(DeclStmt, isUsingDirective)
    {
      return Node.isSingleDecl() && isa<UsingDirectiveDecl>(Node.getSingleDecl());
    }
#ifdef _MSC_VER
#pragma warning(pop)
#endif

    ast_matchers::internal::VariadicDynCastAllOfMatcher<Stmt, ConceptSpecializationExpr> const
      conceptSpecializationExpr; // NOLINT(readability-identifier-naming) -- matcher spelling

    void recordDirective(DeclStmt const& statement, ASTContext& context, BlockScopeNames& names)
    {
      auto end = SourceLocation{};
      auto node = DynTypedNode::create(statement);

      // A label can separate the directive from its block.
      while (true)
      {
        auto const parents = context.getParents(node);
        auto const* parent = parents.empty() ? nullptr : parents[0].get<Stmt>();

        if (parent == nullptr)
        {
          return;
        }

        if (isa<CompoundStmt>(parent))
        {
          end = parent->getEndLoc();
          break;
        }

        node = parents[0];
      }

      names.addDirective(cast<UsingDirectiveDecl>(statement.getSingleDecl()), end, context.getSourceManager());
    }
  } // namespace

  RedundantNamespaceQualificationCheck::RedundantNamespaceQualificationCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}, _blockScopeNamesPtr{std::make_unique<BlockScopeNames>()}
  {
  }

  RedundantNamespaceQualificationCheck::~RedundantNamespaceQualificationCheck() = default;

  void RedundantNamespaceQualificationCheck::onEndOfTranslationUnit()
  {
    _blockScopeNamesPtr = std::make_unique<BlockScopeNames>();
  }

  void RedundantNamespaceQualificationCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(declStmt(isUsingDirective()).bind("directive"), this);

    // Diagnose written expressions once, not their default-use or implicit
    // instantiation copies. Lookup proofs below still reject dependent calls.
    finder->addMatcher(traverse(TK_IgnoreUnlessSpelledInSource, declRefExpr(hasWrittenQualifier()).bind("use")), this);
    finder->addMatcher(traverse(TK_IgnoreUnlessSpelledInSource, typeLoc(hasWrittenQualifier()).bind("use")), this);
    finder->addMatcher(conceptSpecializationExpr(hasWrittenQualifier()).bind("use"), this);
  }

  void RedundantNamespaceQualificationCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;

    if (auto const* directive = result.Nodes.getNodeAs<DeclStmt>("directive"); directive != nullptr)
    {
      recordDirective(*directive, *result.Context, *_blockScopeNamesPtr);
      return;
    }

    auto const use = result.Nodes.getMap().find("use");

    if (use == result.Nodes.getMap().end())
    {
      return;
    }

    auto const& node = use->second;
    auto const specLoc = qualifierLoc(node);
    auto const chain = qualifierChain(specLoc);

    // A leading :: or type cannot be removed. Avoid building the AST parent
    // map for these uses, but keep namespace prefixes such as q::Outer::.
    if (chain.empty() || chain.back().getNestedNameSpecifier().getKind() != NestedNameSpecifier::Kind::Namespace)
    {
      return;
    }

    auto const loc = specLoc.getBeginLoc();
    auto sourceQuery = SourceQuery{*result.Context, node};
    auto const optEnclosingDeclarations = sourceQuery.sourceDeclarations(node, true, {}, loc);

    if (!optEnclosingDeclarations)
    {
      return;
    }

    struct EnclosingScope
    {
      Decl const* declaration;
      LookupScopes scopes;
    };

    auto enclosingScopes = SmallVector<EnclosingScope, 2>{};

    for (auto const* declaration : *optEnclosingDeclarations)
    {
      auto scopes = lookupScopes(declaration, loc, sm);

      if (scopes.empty())
      {
        return;
      }

      enclosingScopes.push_back({.declaration = declaration, .scopes = std::move(scopes)});
    }

    auto lastRedundant = NestedNameSpecifierLoc{};
    auto firstRemaining = NestedNameSpecifierLoc{};

    for (auto const& specLocItem : llvm::reverse(chain))
    {
      if (!std::ranges::all_of(enclosingScopes,
                               [&specLocItem](auto const& scope)
                               { return isNamespaceRedundant(specLocItem, scope.scopes); }))
      {
        firstRemaining = specLocItem;
        break;
      }

      lastRedundant = specLocItem;
    }

    if (!lastRedundant || needsQualifier(node, firstRemaining))
    {
      return;
    }

    // Removing q:: from q::Outer::Inner changes lookup of Outer, not Inner.
    // Require the source declaration in q and no uncertain or closer lookup.
    auto const* firstDeclaration = firstSurvivingDeclaration(node, firstRemaining);

    if (!hasSameNamespaceLookup(firstDeclaration, lastRedundant, loc, sm))
    {
      return;
    }

    // Only a potentially redundant qualifier needs the outer source-owner
    // proof. Template parameter defaults and requires bodies can have semantic
    // namespace contexts, so nearest DeclContext alone is insufficient.
    // In Outer<T>::Inner, a value named Outer does hide the template.
    auto const remainingType = firstRemaining.getAsTypeLoc();
    bool const hasSurvivingQualifier =
      firstRemaining && (remainingType.isNull() || remainingType.getAs<TemplateSpecializationTypeLoc>().isNull());
    auto const name = firstDeclaration->getDeclName();

    if (sourceQuery.memberAccess() != nullptr &&
        canMemberLookupDiffer(sourceQuery.memberAccess(), firstDeclaration, hasSurvivingQualifier))
    {
      return;
    }

    if (llvm::any_of(sourceQuery.functionTypes(),
                     [name, loc, &sm, hasSurvivingQualifier](FunctionTypeLoc functionType)
                     {
                       return llvm::any_of(functionType.getParams(),
                                           [name, loc, &sm, hasSurvivingQualifier](auto const* parameter)
                                           {
                                             return parameter != nullptr &&
                                                    canHideFunctionParameterAt(
                                                      *parameter, name, loc, sm, hasSurvivingQualifier);
                                           });
                     }))
    {
      return;
    }

    auto const unqualifiedName = hasSurvivingQualifier ? DeclarationName{} : name;
    bool const useHasFunctionBodyOwners =
      !sourceQuery.hasNearestRequiresExpression() &&
      std::ranges::all_of(enclosingScopes,
                          [loc, &sm](auto const& scope)
                          { return hasFunctionBodyLookupOwners(scope.scopes.front().context, loc, sm); });
    auto const optOwners = useHasFunctionBodyOwners ? optEnclosingDeclarations
                                                    : sourceQuery.sourceDeclarations(node, false, unqualifiedName, loc);

    if (!optOwners ||
        std::ranges::any_of(*optOwners,
                            [name, loc, &sm, hasSurvivingQualifier](auto const* owner)
                            {
                              return hasShadowingTemplateParameter(owner, name, loc, sm, hasSurvivingQualifier) ||
                                     hasShadowingFunctionParameter(owner, name, loc, sm, hasSurvivingQualifier);
                            }) ||
        std::ranges::any_of(
          enclosingScopes,
          [this, name, &lastRedundant, loc, &sm, hasSurvivingQualifier, &sourceQuery](auto const& scope)
          {
            return LookupShadowQuery{
              name,
              lastRedundant,
              scope.declaration,
              loc,
              sm,
              hasSurvivingQualifier,
              sourceQuery,
              *_blockScopeNamesPtr,
            }
              .hasShadowingDeclaration(scope.scopes);
          }))
    {
      return;
    }

    // Ordinary lookup alone is insufficient when complete removal turns a
    // namespace-qualified call into an unqualified call and enables ADL.
    // A surviving qualifier (including a record) still suppresses ADL.
    if (auto const* reference = node.get<DeclRefExpr>();
        reference != nullptr && isa<FunctionDecl>(reference->getDecl()) && !hasSurvivingQualifier &&
        std::ranges::any_of(enclosingScopes,
                            [&result, reference](auto const& scope)
                            {
                              return !hasSafeUnqualifiedFunctionUse(
                                *result.Context, reference, scope.declaration, scope.scopes.front().context);
                            }))
    {
      return;
    }

    auto const range = SourceRange{loc, lastRedundant.getEndLoc()};
    auto const charRange = CharSourceRange::getCharRange(
      range.getBegin(), Lexer::getLocForEndOfToken(range.getEnd(), 0, sm, result.Context->getLangOpts()));
    auto const redundantText = Lexer::getSourceText(charRange, sm, result.Context->getLangOpts());

    if (!redundantText.ends_with("::"))
    {
      return;
    }

    diag(loc, "redundant namespace qualification '%0'") << redundantText;
  }
} // namespace clang::tidy::aobus
