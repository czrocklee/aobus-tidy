// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseCtadCheck.h"

#include "InitializationHelpers.h"
#include "semantics/Equivalence.h"
#include "semantics/Initialization.h"
#include "support/QualifiedNames.h"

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
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLExtras.h>

#include <algorithm>
#include <cstdint>
#include <string>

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

    std::string getConstructedTemplateName(QualType type)
    {
      auto const* spec = getTemplateSpecialization(type);

      if (spec == nullptr)
      {
        return "";
      }

      return spec->getSpecializedTemplate()->getQualifiedNameAsString();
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

    bool hasPrimitiveDeducedTemplateArgument(llvm::ArrayRef<TemplateArgument> arguments)
    {
      return std::ranges::any_of(arguments,
                                 [](TemplateArgument const& argument)
                                 {
                                   if (argument.getKind() == TemplateArgument::Pack)
                                   {
                                     return hasPrimitiveDeducedTemplateArgument(argument.pack_elements());
                                   }

                                   return argument.getKind() == TemplateArgument::Type &&
                                          isPrimitiveTemplateArgumentType(argument.getAsType());
                                 });
    }

    bool isDeducedTemplateTypeLoc(TypeLoc typeLoc)
    {
      return !typeLoc.getUnqualifiedLoc().getAs<DeducedTemplateSpecializationTypeLoc>().isNull();
    }

    bool hasPrimitiveDeducedTemplateArgument(QualType type)
    {
      auto const* spec = getTemplateSpecialization(type);
      return spec != nullptr && hasPrimitiveDeducedTemplateArgument(spec->getTemplateArgs().asArray());
    }

    AST_MATCHER(QualType, hasPrimitiveDeduction)
    {
      return hasPrimitiveDeducedTemplateArgument(Node);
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

      if (primary == nullptr || tsLoc.getQualifierLoc())
      {
        return false;
      }

      for (; scope != nullptr; scope = scope->getLookupParent())
      {
        if (auto const* record = dyn_cast<CXXRecordDecl>(scope);
            record != nullptr && (declaresSameEntity(record->getDescribedClassTemplate(), primary) ||
                                  isSpecializationOf(*record, *primary) || hasSpecializedBase(*record, *primary)))
        {
          return true;
        }
      }

      return false;
    }

    // Closure types and unnamed classes and enumerations have no name to spell.
    bool hasUnnamedArgument(ArrayRef<TemplateArgument> arguments)
    {
      return std::ranges::any_of(
        arguments,
        [](TemplateArgument const& argument)
        {
          if (argument.getKind() == TemplateArgument::Pack)
          {
            return hasUnnamedArgument(argument.pack_elements());
          }

          auto type = argument.getKind() == TemplateArgument::Type ? argument.getAsType() : QualType{};

          while (!type.isNull() && !type->getPointeeType().isNull())
          {
            type = type->getPointeeType();
          }

          auto const* tag = type.isNull() ? nullptr : type->getBaseElementTypeUnsafe()->getAsTagDecl();
          auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(tag);
          return tag != nullptr &&
                 ((tag->getIdentifier() == nullptr && tag->getTypedefNameForAnonDecl() == nullptr) ||
                  (specialization != nullptr && hasUnnamedArgument(specialization->getTemplateArgs().asArray())));
        });
    }

    // A copy with the arguments of the original says that it does not wrap the original.
    bool isCopy(CXXConstructExpr const& construct)
    {
      auto const arguments = initializationArguments(construct);
      return arguments.size() == 1 &&
             ASTContext::hasSameUnqualifiedType(arguments.front()->IgnoreImplicit()->getType(), construct.getType());
    }

    // std::vector(10, item) holds ten items, but std::vector{10, item} would hold two. The arguments keep them apart.
    bool isFill(CXXConstructExpr const& construct)
    {
      auto const arguments = initializationArguments(construct);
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
      return specialization != nullptr && isPortable(construct, *specialization) && !isCopy(construct) &&
             !isFill(construct) && !hasPrimitiveDeducedTemplateArgument(construct.getType()) &&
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

    AST_MATCHER(VarDecl, spellsTemplateArguments)
    {
      auto const* typeInfo = Node.getTypeSourceInfo();
      return typeInfo != nullptr && !getExplicitTemplateTypeLoc(typeInfo->getTypeLoc()).isNull();
    }

    void reportPrimitiveDeductionWarning(ClangTidyCheck& check, SourceLocation loc, QualType type, bool supportsToArray)
    {
      auto const deducedType = type.getCanonicalType().getUnqualifiedType();

      if (supportsToArray && getConstructedTemplateName(type) == "std::array")
      {
        check.diag(loc, "CTAD deduces primitive elements for %0; use std::to_array<T>({...}) so the size stays deduced")
          << deducedType;
        return;
      }

      check.diag(loc, "CTAD deduces primitive template arguments for %0; spell the template arguments explicitly")
        << deducedType;
    }

    bool isReportable(SourceLocation loc, SourceManager const& sm)
    {
      return loc.isValid() && !loc.isMacroID() && !sm.isInSystemHeader(loc);
    }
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

    auto const primitiveDeduction = allOf(hasTypeLoc(loc(deducedTemplateSpecializationType())),
                                          hasType(hasPrimitiveDeduction()),
                                          unless(isExpansionInSystemHeader()));

    finder->addMatcher(
      cxxTemporaryObjectExpr(primitiveDeduction, unless(isInTemplateInstantiation())).bind("deduced_temp_obj"), this);
    finder->addMatcher(
      cxxFunctionalCastExpr(primitiveDeduction, unless(isInTemplateInstantiation())).bind("deduced_cast"), this);
    finder->addMatcher(
      varDecl(unless(isImplicit()), unless(parmVarDecl()), primitiveDeduction, unless(isInstantiated()))
        .bind("deduced_var"),
      this);
  }

  // Macro arguments such as CHECK(x == std::vector{1}) are written by the author, so the
  // primitive-deduction rule follows them to their spelling. Macro bodies stay exempt.
  void UseCtadCheck::checkDeduced(TypeSourceInfo const* typeInfo,
                                  QualType type,
                                  SourceLocation loc,
                                  Expr const* init,
                                  SourceManager const& sm)
  {
    while (loc.isMacroID() && sm.isMacroArgExpansion(loc))
    {
      loc = sm.getImmediateSpellingLoc(loc);
    }

    if (auto const* specialization = getTemplateSpecialization(type);
        typeInfo != nullptr && isDeducedTemplateTypeLoc(typeInfo->getTypeLoc()) && isReportable(loc, sm) &&
        (specialization == nullptr || !hasUnnamedArgument(specialization->getTemplateArgs().asArray())))
    {
      // Copy deduction passes an existing std::array, not elements for to_array.
      // Elided copies can appear as a transparent list around that array.
      auto const* list = init != nullptr ? dyn_cast<InitListExpr>(init->IgnoreImplicit()) : nullptr;
      reportPrimitiveDeductionWarning(
        *this, loc, type, getLangOpts().CPlusPlus20 && list != nullptr && !list->isTransparent());
    }
  }

  void UseCtadCheck::checkExplicit(TypeSourceInfo const* typeInfo,
                                   SourceLocation loc,
                                   Expr const* init,
                                   DynTypedNode const& node,
                                   ASTContext& context)
  {
    auto const tsLoc = getExplicitTemplateTypeLoc(typeInfo->getTypeLoc());
    auto const* construct = init != nullptr ? dyn_cast<CXXConstructExpr>(init->IgnoreImplicit()) : nullptr;

    if (!isReportable(loc, context.getSourceManager()) || tsLoc.isNull() || construct == nullptr ||
        initializationArguments(*construct).empty() || hasPrimitiveWrittenTemplateArgument(tsLoc))
    {
      return;
    }

    auto const* written = tsLoc.getTypePtr()->getTemplateName().getAsTemplateDecl();

    // An alias can be exempt on its own.
    if (written == nullptr || hasAnyQualifiedName(*written, _ignoredTemplates) ||
        (isa<TypeAliasTemplateDecl>(written) && !getLangOpts().CPlusPlus20) ||
        !canOmitArguments(*construct, _ignoredTemplates) ||
        isCurrentSpecialization(tsLoc, enclosingContext(node, context)))
    {
      return;
    }

    _context = &context;
    _candidates.push_back({.node = node, .location = loc, .templateName = written});
  }

  void UseCtadCheck::onEndOfTranslationUnit()
  {
    for (auto const& candidate : _candidates)
    {
      if (compareInitialization(candidate.node, InitializationForm::DeducedType, *_context) == Equivalence::Same)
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
      checkExplicit(typeInfo, loc, allocation->getInitializer(), DynTypedNode::create(*allocation), context);

      if (hasPrimitiveDeducedTemplateArgument(allocation->getAllocatedType()))
      {
        // A call to std::to_array cannot replace the type here.
        checkDeduced(typeInfo, allocation->getAllocatedType(), loc, nullptr, sm);
      }
    }
    else if (auto const* varDecl = result.Nodes.getNodeAs<VarDecl>("var_decl"); varDecl != nullptr)
    {
      // Other redeclarations have no initializer to deduce from.
      if (auto const* init = varDecl->getInit();
          init != nullptr &&
          !hasOtherDeclaration(*varDecl, getExplicitTemplateTypeLoc(varDecl->getTypeSourceInfo()->getTypeLoc()), sm))
      {
        checkExplicit(
          varDecl->getTypeSourceInfo(), varDecl->getBeginLoc(), init, DynTypedNode::create(*varDecl), context);
      }
    }
  }
} // namespace clang::tidy::aobus
