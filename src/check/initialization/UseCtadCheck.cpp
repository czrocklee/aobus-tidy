// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseCtadCheck.h"

#include "InitializationComparison.h"
#include "InitializerSyntax.h"
#include "analysis/Equivalence.h"
#include "analysis/QualifiedNames.h"
#include "analysis/SemaQuery.h"
#include "analysis/SourceLocations.h"
#include "analysis/ValueTypes.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/NestedNameSpecifier.h> // NOLINT(misc-include-cleaner) -- inline location accessors
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/Lexer.h>
#include <clang/Sema/Sema.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallBitVector.h>
#include <llvm/ADT/SmallPtrSet.h>

#include <cstdint>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    TemplateSpecializationTypeLoc getExplicitTemplateTypeLoc(TypeLoc typeLoc)
    {
      return typeLoc.getUnqualifiedLoc().getAs<TemplateSpecializationTypeLoc>();
    }

    ClassTemplateSpecializationDecl const* getTemplateSpecialization(QualType type)
    {
      if (type.isNull())
      {
        return nullptr;
      }

      return dyn_cast_or_null<ClassTemplateSpecializationDecl>(type.getCanonicalType()->getAsCXXRecordDecl());
    }

    // Primitive template arguments stay spelled, matching the local-initialization rule
    // that writes primitive types instead of deducing them. Enums such as std::byte are
    // not primitive.
    bool isPrimitiveTemplateArgumentType(QualType type)
    {
      auto const canonical = type.getCanonicalType();
      return !canonical->isEnumeralType() && (canonical->isArithmeticType() || canonical->isAnyCharacterType());
    }

    bool hasPrimitiveWrittenTemplateArgument(TemplateSpecializationTypeLoc tsLoc)
    {
      for (std::uint32_t i = 0; i < tsLoc.getNumArgs(); ++i)
      {
        if (auto const argument = tsLoc.getArgLoc(i).getArgument();
            argument.getKind() == TemplateArgument::Type && isPrimitiveTemplateArgumentType(argument.getAsType()))
        {
          return true;
        }
      }

      return false;
    }

    bool hasPrimitiveTypeArgument(ArrayRef<TemplateArgument> arguments)
    {
      return llvm::any_of(typeArguments(arguments), isPrimitiveTemplateArgumentType);
    }

    // An untyped braced argument only deduces an array or initializer_list element, and only if nonempty.
    bool isDeductionInput(Expr const& argument, QualType parameter, Sema& sema)
    {
      if (argument.isDefaultArgument())
      {
        return false;
      }

      auto const* value = argument.IgnoreImplicit();

      if (auto const* list = dyn_cast<CXXStdInitializerListExpr>(value); list != nullptr)
      {
        value = list->getSubExpr()->IgnoreImplicit();
      }

      if (auto const* list = dyn_cast<InitListExpr>(value); list != nullptr)
      {
        auto element = QualType{};

        if (auto const* array = parameter->getAsArrayTypeUnsafe(); array != nullptr)
        {
          element = array->getElementType();
        }
        else if (!sema.isStdInitializerList(parameter, &element))
        {
          return false;
        }

        auto const* written = list->getSyntacticForm();
        auto const clauses = (written != nullptr ? written : list)->inits();
        return llvm::any_of(clauses, [&](Expr const* clause) { return isDeductionInput(*clause, element, sema); });
      }

      auto const* construct = dyn_cast<CXXConstructExpr>(value);
      return construct == nullptr || !construct->isListInitialization() || isa<CXXTemporaryObjectExpr>(construct);
    }

    // A parameter can be deduced even when its value happens to equal the default, as in Box(T) with T = int.
    bool isParameterInput(CXXConstructExpr const* construct,
                          FunctionDecl const* pattern,
                          TemplateParameterList const& parameters,
                          TemplateTypeParmDecl const& parameter)
    {
      auto& context = parameter.getASTContext();
      auto* sema = semaFor(context);

      if (sema == nullptr || construct == nullptr || pattern == nullptr)
      {
        return false;
      }

      auto used = llvm::SmallBitVector{parameters.size()};
      auto const deduces = [&](auto const& pair)
      {
        auto const& [argument, input] = pair;

        auto const type = input->getType().getNonReferenceType();

        if (!isDeductionInput(*argument, type, *sema))
        {
          return false;
        }

        auto const* types = TemplateArgumentList::CreateCopy(context, TemplateArgument{type});
        sema->MarkUsedTemplateParameters(*types, /*OnlyDeduced=*/true, parameter.getDepth(), used);
        return used.test(parameter.getIndex());
      };
      return llvm::any_of(llvm::zip(construct->arguments(), pattern->parameters()), deduces);
    }

    bool isGuideInput(FunctionTemplateDecl const& guide, std::uint32_t index, CXXConstructExpr const* construct)
    {
      auto const* function = guide.getTemplatedDecl();
      auto const* result = function->getReturnType()->getAs<TemplateSpecializationType>();
      auto const slot = result != nullptr ? typeArgumentAt(result->template_arguments(), index) : QualType{};
      auto* sema = semaFor(guide.getASTContext());

      if (sema == nullptr || slot.isNull() || !slot->isDependentType())
      {
        return false;
      }

      auto const& parameters = *guide.getTemplateParameters();
      auto used = llvm::SmallBitVector{parameters.size()};
      sema->MarkUsedTemplateParameters(TemplateArgument{slot}, parameters.getDepth(), used);
      return llvm::any_of(
        used.set_bits(),
        [&](std::uint32_t position)
        {
          auto const* parameter = dyn_cast<TemplateTypeParmDecl>(parameters.getParam(position));
          return parameter != nullptr &&
                 (!parameter->hasDefaultArgument() || isParameterInput(construct, function, parameters, *parameter));
        });
    }

    // Clang stores the selected guide's return type, including its sugar. Inspect the original result slot:
    // the same typedef can come from a fixed alias or from substituting a caller's type into Id<U>::type.
    bool isDeducedGuideSlot(TemplateSpecializationType const& result,
                            std::uint32_t index,
                            CXXConstructExpr const* construct)
    {
      auto const slot = typeArgumentAt(result.template_arguments(), index);
      auto* primary = result.getTemplateName().getAsTemplateDecl();

      if (slot.isNull() || primary == nullptr)
      {
        return false;
      }

      if (auto const* subst = slot->getAs<SubstTemplateTypeParmType>(); subst != nullptr)
      {
        auto const* guide = dyn_cast<FunctionTemplateDecl>(subst->getAssociatedDecl());

        if (guide != nullptr && isa<CXXDeductionGuideDecl>(guide->getTemplatedDecl()))
        {
          auto const& parameter = *subst->getReplacedParameter();
          return !parameter.hasDefaultArgument() ||
                 isParameterInput(construct, guide->getTemplatedDecl(), *guide->getTemplateParameters(), parameter);
        }
      }

      auto const name = primary->getASTContext().DeclarationNames.getCXXDeductionGuideName(primary);
      auto const matches = [&](FunctionDecl const* candidate)
      { return candidate->isUsed() && candidate->getReturnType()->getAs<TemplateSpecializationType>() == &result; };
      bool found = false;

      for (auto const* entry : primary->getDeclContext()->getRedeclContext()->lookup(name))
      {
        if (auto const* candidate = dyn_cast<FunctionDecl>(entry); candidate != nullptr && matches(candidate))
        {
          return false;
        }

        if (auto const* pattern = dyn_cast<FunctionTemplateDecl>(entry);
            pattern != nullptr && llvm::any_of(pattern->specializations(), matches))
        {
          if (!isGuideInput(*pattern, index, construct))
          {
            return false;
          }

          found = true;
        }
      }

      return found;
    }

    bool hasDeducedPrimitive(DeducedTemplateSpecializationTypeLoc loc,
                             QualType deducedType,
                             ClassTemplateSpecializationDecl const& specialization,
                             Expr const* init)
    {
      auto const arguments = specialization.getTemplateArgs().asArray();
      auto const* written = loc.getTypePtr()->getTemplateName().getAsTemplateDecl();

      // Only the varying positions in an alias such as pair<unsigned, T> can come from the caller.
      if (auto const* alias = dyn_cast_or_null<TypeAliasTemplateDecl>(written); alias != nullptr)
      {
        auto const underlying = alias->getTemplatedDecl()->getUnderlyingType().getCanonicalType();
        auto const* pattern = underlying->getAs<TemplateSpecializationType>();

        if (pattern == nullptr)
        {
          return false;
        }

        auto const slots = typeArguments(pattern->template_arguments());
        auto const types = typeArguments(arguments);
        return llvm::any_of(llvm::zip(slots, types),
                            [](auto const& pair)
                            {
                              auto const& [slot, type] = pair;
                              return slot->isDependentType() && isPrimitiveTemplateArgumentType(type);
                            });
      }

      // A guide returning Box<> supplies the default even if the constructor of Box takes T.
      // The canonical specialization loses the distinction between Box<> and Box<unsigned>.
      auto const* deduced = deducedType->getContainedDeducedType();
      auto const* guideResult = deduced != nullptr ? deducedType->getAs<TemplateSpecializationType>() : nullptr;
      auto const* construct = init != nullptr ? dyn_cast<CXXConstructExpr>(init->IgnoreImplicit()) : nullptr;
      auto const* parameters = specialization.getSpecializedTemplate()->getTemplateParameters();
      auto const isDeduced = [&](auto const& pair)
      {
        auto const& [argument, parameter] = pair;

        if (argument.getKind() == TemplateArgument::Pack)
        {
          return hasPrimitiveTypeArgument(argument.pack_elements());
        }

        if (auto const* type = dyn_cast<TemplateTypeParmDecl>(parameter);
            type != nullptr && argument.getKind() == TemplateArgument::Type &&
            isPrimitiveTemplateArgumentType(argument.getAsType()))
        {
          if (guideResult != nullptr)
          {
            return isDeducedGuideSlot(*guideResult, type->getIndex(), construct);
          }

          auto const* pattern =
            construct != nullptr ? construct->getConstructor()->getTemplateInstantiationPattern() : nullptr;
          return !type->hasDefaultArgument() ||
                 !isSubstitutedDefaultArgument(
                   specialization.getASTContext(), argument, type, arguments, type->getDepth()) ||
                 (pattern != nullptr &&
                  pattern->getDeclContext()->Equals(specialization.getSpecializedTemplate()->getTemplatedDecl()) &&
                  isParameterInput(construct, pattern, *parameters, *type));
        }

        return false;
      };
      return llvm::any_of(llvm::zip(arguments, *parameters), isDeduced);
    }

    bool isSpecializationOf(CXXRecordDecl const& record, ClassTemplateDecl const& primary)
    {
      auto const* specialization = dyn_cast<ClassTemplateSpecializationDecl>(&record);
      return specialization != nullptr && declaresSameEntity(specialization->getSpecializedTemplate(), &primary);
    }

    bool hasSpecializedBase(CXXRecordDecl const& record, ClassTemplateDecl const& primary)
    {
      return record.hasDefinition() && llvm::any_of(record.bases(),
                                                    [&primary](CXXBaseSpecifier const& specifier)
                                                    {
                                                      auto const* base = specifier.getType()->isDependentType()
                                                                           ? nullptr
                                                                           : specifier.getType()->getAsCXXRecordDecl();
                                                      return base != nullptr && (isSpecializationOf(*base, primary) ||
                                                                                 hasSpecializedBase(*base, primary));
                                                    });
    }

    DeclContext const* enclosingContext(DynTypedNode node, ASTContext& context)
    {
      while (node.get<Decl>() == nullptr)
      {
        auto const parents = context.getParents(node);

        if (parents.empty())
        {
          return nullptr;
        }

        node = parents[0];
      }

      auto const* declaration = node.get<Decl>();
      auto const* scope = dyn_cast<DeclContext>(declaration);
      return scope != nullptr ? scope : declaration->getLexicalDeclContext();
    }

    // Inside C<T> and classes derived from it, a bare C names that specialization.
    bool isCurrentSpecialization(TemplateSpecializationTypeLoc tsLoc, DeclContext const* scope)
    {
      auto const* primary =
        dyn_cast_or_null<ClassTemplateDecl>(tsLoc.getTypePtr()->getTemplateName().getAsTemplateDecl());

      if (primary == nullptr)
      {
        return false;
      }

      auto const injectsName = [&](CXXRecordDecl const* record)
      {
        return record != nullptr && (declaresSameEntity(record->getDescribedClassTemplate(), primary) ||
                                     isSpecializationOf(*record, *primary) || hasSpecializedBase(*record, *primary));
      };

      if (auto const qualifier = tsLoc.getQualifierLoc(); qualifier)
      {
        return injectsName(qualifier.getNestedNameSpecifier().getAsRecordDecl());
      }

      for (; scope != nullptr; scope = scope->getLookupParent())
      {
        if (injectsName(dyn_cast<CXXRecordDecl>(scope)))
        {
          return true;
        }
      }

      return false;
    }

    // Closure types and unnamed classes and enumerations have no name to spell.
    bool hasUnnamedArgument(ArrayRef<TemplateArgument> arguments, llvm::SmallPtrSetImpl<CXXRecordDecl const*>& seen)
    {
      return llvm::any_of(
        typeArguments(arguments),
        [&](QualType type)
        {
          while (!type->getPointeeType().isNull())
          {
            type = type->getPointeeType();
          }

          auto const* tag = type->getBaseElementTypeUnsafe()->getAsTagDecl();
          auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(tag);
          return tag != nullptr &&
                 ((tag->getIdentifier() == nullptr && tag->getTypedefNameForAnonDecl() == nullptr) ||
                  (specialization != nullptr && seen.insert(specialization->getCanonicalDecl()).second &&
                   hasUnnamedArgument(specialization->getTemplateArgs().asArray(), seen)));
        });
    }

    // A copy with the arguments of the original says that it does not wrap the original.
    bool isCopy(CXXConstructExpr const& construct, ArrayRef<Expr const*> arguments)
    {
      return arguments.size() == 1 &&
             ASTContext::hasSameUnqualifiedType(arguments.front()->IgnoreImplicit()->getType(), construct.getType());
    }

    // std::vector(10, item) holds ten items, but std::vector{10, item} would hold two. The arguments keep them apart.
    bool isFill(CXXConstructExpr const& construct, ArrayRef<Expr const*> arguments)
    {
      auto const& record = *construct.getConstructor()->getParent();
      return !construct.isListInitialization() && arguments.size() == 2 && record.isInStdNamespace() &&
             arguments.front()->IgnoreImplicit()->getType()->isIntegerType() && hasInitializerListConstructor(record);
    }

    // Compilers do not deduce alike from inherited constructors, which take part only from C++23 onward, and for
    // templates that are members of other templates.
    bool isPortable(CXXConstructExpr const& construct, ClassTemplateSpecializationDecl const& specialization)
    {
      auto const& primary = *specialization.getSpecializedTemplate();
      return !construct.getConstructor()->isInheritingConstructor() && primary.getTemplateDepth() == 0 &&
             primary.getInstantiatedFromMemberTemplate() == nullptr;
    }

    // Whether this check wants the arguments removed if Clang deduces them again.
    bool canOmitArguments(CXXConstructExpr const& construct, ArrayRef<StringRef> ignoredTemplates)
    {
      auto const* specialization = getTemplateSpecialization(construct.getType());

      if (specialization == nullptr || !isPortable(construct, *specialization))
      {
        return false;
      }

      auto const arguments = initializationArguments(construct);
      return !arguments.empty() && !isCopy(construct, arguments) && !isFill(construct, arguments) &&
             !hasPrimitiveTypeArgument(specialization->getTemplateArgs().asArray()) &&
             !hasAnyQualifiedName(*specialization->getSpecializedTemplate(), ignoredTemplates);
    }

    // Every declarator of 'C<T> a{x}, b;' would need the same deduced type.
    bool hasOtherDeclaration(VarDecl const& variable, TemplateSpecializationTypeLoc tsLoc, SourceManager const& sm)
    {
      auto const& languageOptions = variable.getLangOpts();
      auto const next = [&](SourceLocation location)
      { return Lexer::findNextToken(location, sm, languageOptions, false); };
      auto optToken = next(tsLoc.getEndLoc());

      while (optToken && optToken->is(tok::raw_identifier) &&
             llvm::is_contained({"const", "volatile"}, optToken->getRawIdentifier()))
      {
        optToken = next(optToken->getLocation());
      }

      // A redeclaration can qualify the name.
      auto const name = variable.getQualifierLoc() ? variable.getQualifierLoc().getBeginLoc() : variable.getLocation();
      auto const optEnd = next(variable.getSourceRange().getEnd());
      return !optToken || optToken->getLocation() != name || (optEnd && optEnd->is(tok::comma));
    }

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4100)
#endif
    AST_MATCHER(VarDecl, spellsTemplateArguments)
    {
      auto const* typeInfo = Node.getTypeSourceInfo();
      return typeInfo != nullptr && !getExplicitTemplateTypeLoc(typeInfo->getTypeLoc()).isNull();
    }
#ifdef _MSC_VER
#pragma warning(pop)
#endif
  } // namespace

  UseCtadCheck::UseCtadCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _ignoredTemplates{utils::options::parseStringList(Options.get("IgnoredTemplates", ""))}
  {
  }

  void UseCtadCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "IgnoredTemplates", utils::options::serializeStringList(_ignoredTemplates));
  }

  void UseCtadCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    auto const explicitTemplateTypeLoc = templateSpecializationTypeLoc();

    finder->addMatcher(cxxTemporaryObjectExpr(unless(isExpansionInSystemHeader()),
                                              hasTypeLoc(explicitTemplateTypeLoc),
                                              hasAnyArgument(unless(cxxDefaultArgExpr())),
                                              unless(isInTemplateInstantiation()))
                         .bind("temp_obj"),
                       this);

    // T(x) with one argument is a cast, and new keeps the type apart from the construction.
    finder->addMatcher(
      cxxFunctionalCastExpr(
        unless(isExpansionInSystemHeader()), hasTypeLoc(explicitTemplateTypeLoc), unless(isInTemplateInstantiation()))
        .bind("functional_cast"),
      this);
    finder->addMatcher(
      cxxNewExpr(unless(isExpansionInSystemHeader()), unless(isInTemplateInstantiation())).bind("new"), this);

    finder->addMatcher(varDecl(unless(isExpansionInSystemHeader()),
                               unless(isImplicit()),
                               unless(parmVarDecl()),
                               spellsTemplateArguments(),
                               unless(isInstantiated()))
                         .bind("var_decl"),
                       this);

    auto const deduced =
      allOf(hasTypeLoc(loc(deducedTemplateSpecializationType())), unless(isExpansionInSystemHeader()));

    finder->addMatcher(
      cxxTemporaryObjectExpr(deduced, unless(isInTemplateInstantiation())).bind("deduced_temp_obj"), this);
    finder->addMatcher(cxxFunctionalCastExpr(deduced, unless(isInTemplateInstantiation())).bind("deduced_cast"), this);
    finder->addMatcher(
      varDecl(unless(isImplicit()), unless(parmVarDecl()), deduced, unless(isInstantiated())).bind("deduced_var"),
      this);
  }

  // Macro arguments such as CHECK(x == std::vector{1}) are written by the author, so the
  // primitive-deduction rule follows them to their spelling. Macro bodies stay exempt.
  void UseCtadCheck::checkDeduced(TypeSourceInfo const* typeInfo,
                                  QualType type,
                                  SourceLocation loc,
                                  Expr const* init,
                                  SourceManager const& sm,
                                  bool isAllocation)
  {
    while (loc.isMacroID() && sm.isMacroArgExpansion(loc))
    {
      loc = sm.getImmediateSpellingLoc(loc);
    }

    if (typeInfo == nullptr || !isUserFileLocation(loc, sm))
    {
      return;
    }

    auto const deduced = typeInfo->getTypeLoc().getUnqualifiedLoc().getAs<DeducedTemplateSpecializationTypeLoc>();

    if (deduced.isNull())
    {
      return;
    }

    auto const* specialization = getTemplateSpecialization(type);

    auto seen = llvm::SmallPtrSet<CXXRecordDecl const*, 8>{};

    if (specialization == nullptr || !hasDeducedPrimitive(deduced, type, *specialization, init) ||
        hasUnnamedArgument(specialization->getTemplateArgs().asArray(), seen))
    {
      return;
    }

    // A call cannot replace the type after new. A transparent list wraps an array copy, not its elements.
    auto const* list = init != nullptr ? dyn_cast<InitListExpr>(init->IgnoreImplicit()) : nullptr;
    auto const deducedType = type.getCanonicalType().getUnqualifiedType();

    if (!isAllocation && getLangOpts().CPlusPlus20 && list != nullptr && !list->isTransparent() &&
        specialization->getSpecializedTemplate()->getQualifiedNameAsString() == "std::array")
    {
      diag(loc, "CTAD deduces primitive elements for %0; use std::to_array<T>({...}) so the size stays deduced")
        << deducedType;
      return;
    }

    diag(loc, "CTAD deduces primitive template arguments for %0; spell the template arguments explicitly")
      << deducedType;
  }

  void UseCtadCheck::checkExplicit(TypeSourceInfo const* typeInfo,
                                   SourceLocation loc,
                                   Expr const* init,
                                   DynTypedNode const& node,
                                   ASTContext& context)
  {
    auto const tsLoc = getExplicitTemplateTypeLoc(typeInfo->getTypeLoc());
    auto const* construct = init != nullptr ? dyn_cast<CXXConstructExpr>(init->IgnoreImplicit()) : nullptr;

    if (!isUserFileLocation(loc, context.getSourceManager()) || tsLoc.isNull() || construct == nullptr ||
        hasPrimitiveWrittenTemplateArgument(tsLoc))
    {
      return;
    }

    auto const* written = tsLoc.getTypePtr()->getTemplateName().getAsTemplateDecl();

    // An alias can be exempt on its own.
    if (written == nullptr ||
        (isa<TypeAliasTemplateDecl>(written) &&
         (!getLangOpts().CPlusPlus20 || hasAnyQualifiedName(*written, _ignoredTemplates))) ||
        !canOmitArguments(*construct, _ignoredTemplates) ||
        isCurrentSpecialization(tsLoc, enclosingContext(node, context)))
    {
      return;
    }

    _candidates.push_back({.node = node, .location = loc, .templateName = written});
  }

  void UseCtadCheck::onEndOfTranslationUnit()
  {
    for (auto const& candidate : _candidates)
    {
      auto& context = candidate.templateName->getASTContext();

      if (compareInitialization(candidate.node, InitializationForm::DeducedType, context) == Equivalence::Same)
      {
        // Diagnostic only: a reader can prefer the arguments, for example to see the type of a complex argument.
        diag(candidate.location,
             "consider using CTAD (Class Template Argument Deduction) instead of explicit template arguments '%0<...>'")
          << candidate.templateName->getQualifiedNameAsString();
      }
    }

    _candidates.clear();
  }

  void UseCtadCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto& context = *result.Context;

    if (auto const* deducedTempObj = result.Nodes.getNodeAs<CXXTemporaryObjectExpr>("deduced_temp_obj");
        deducedTempObj != nullptr)
    {
      checkDeduced(deducedTempObj->getTypeSourceInfo(),
                   deducedTempObj->getType(),
                   deducedTempObj->getBeginLoc(),
                   deducedTempObj,
                   sm);
    }
    else if (auto const* cast = result.Nodes.getNodeAs<CXXFunctionalCastExpr>("deduced_cast"); cast != nullptr)
    {
      checkDeduced(cast->getTypeInfoAsWritten(), cast->getType(), cast->getBeginLoc(), cast->getSubExpr(), sm);
    }
    else if (auto const* deducedVar = result.Nodes.getNodeAs<VarDecl>("deduced_var"); deducedVar != nullptr)
    {
      checkDeduced(
        deducedVar->getTypeSourceInfo(), deducedVar->getType(), deducedVar->getBeginLoc(), deducedVar->getInit(), sm);
    }
    else if (auto const* tempObj = result.Nodes.getNodeAs<CXXTemporaryObjectExpr>("temp_obj"); tempObj != nullptr)
    {
      checkExplicit(
        tempObj->getTypeSourceInfo(), tempObj->getBeginLoc(), tempObj, DynTypedNode::create(*tempObj), context);
    }
    else if (auto const* functionalCast = result.Nodes.getNodeAs<CXXFunctionalCastExpr>("functional_cast");
             functionalCast != nullptr)
    {
      checkExplicit(functionalCast->getTypeInfoAsWritten(),
                    functionalCast->getBeginLoc(),
                    functionalCast->getSubExpr(),
                    DynTypedNode::create(*functionalCast),
                    context);
    }
    else if (auto const* allocation = result.Nodes.getNodeAs<CXXNewExpr>("new");
             allocation != nullptr && !allocation->isArray())
    {
      auto const* typeInfo = allocation->getAllocatedTypeSourceInfo();
      auto const loc = typeInfo->getTypeLoc().getBeginLoc();
      auto const* init = allocation->getInitializer();
      checkExplicit(typeInfo, loc, init, DynTypedNode::create(*allocation), context);
      checkDeduced(typeInfo, allocation->getAllocatedType(), loc, init, sm, /*isAllocation=*/true);
    }
    else if (auto const* varDecl = result.Nodes.getNodeAs<VarDecl>("var_decl"); varDecl != nullptr)
    {
      // Other redeclarations have no initializer to deduce from.
      if (auto const* init = varDecl->getInit();
          init != nullptr &&
          !hasOtherDeclaration(*varDecl, getExplicitTemplateTypeLoc(varDecl->getTypeSourceInfo()->getTypeLoc()), sm) &&
          !containsReferenceTo(*varDecl, *init))
      {
        checkExplicit(
          varDecl->getTypeSourceInfo(), varDecl->getBeginLoc(), init, DynTypedNode::create(*varDecl), context);
      }
    }
  }
} // namespace clang::tidy::aobus
