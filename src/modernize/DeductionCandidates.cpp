// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "DeductionCandidates.h"

#include "support/Conversions.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>

#include <algorithm>
#include <cstdint>
#include <utility>

namespace clang::tidy::aobus
{
  namespace
  {
    enum class Match : std::uint8_t
    {
      Exact,
      Converted,
      Unknown,
      None,
    };

    using ParameterKey = std::pair<unsigned, unsigned>;
    using Bindings = llvm::SmallDenseMap<ParameterKey, QualType, 4>;

    Match worse(Match lhs, Match rhs)
    {
      return std::max(lhs, rhs);
    }

    QualType canonical(QualType type)
    {
      return type.getCanonicalType();
    }

    ParameterKey parameterKey(TemplateTypeParmType const& type)
    {
      return {type.getDepth(), type.getIndex()};
    }

    // The element type of a std::initializer_list, or a null type for any other type.
    QualType initializerListElement(QualType type)
    {
      auto const isList = [](TemplateDecl const* declaration)
      {
        return declaration != nullptr && declaration->isInStdNamespace() &&
               declaration->getName() == "initializer_list";
      };
      type = canonical(type.getNonReferenceType());

      if (auto const* dependent = type->getAs<TemplateSpecializationType>();
          dependent != nullptr && isList(dependent->getTemplateName().getAsTemplateDecl()))
      {
        return canonical(dependent->template_arguments().front().getAsType());
      }

      auto const* concrete = dyn_cast_or_null<ClassTemplateSpecializationDecl>(type->getAsCXXRecordDecl());
      return concrete != nullptr && isList(concrete->getSpecializedTemplate())
               ? canonical(concrete->getTemplateArgs()[0].getAsType())
               : QualType{};
    }

    bool isInitializerList(QualType type)
    {
      return !initializerListElement(type).isNull();
    }

    struct Pattern final
    {
      TemplateDecl const* declaration = nullptr;
      ArrayRef<TemplateArgument> arguments;
    };

    Pattern templatePattern(QualType type, ASTContext const& context)
    {
      if (auto const* injected = dyn_cast<InjectedClassNameType>(type); injected != nullptr)
      {
        auto const* primary = injected->getDecl()->getDescribedClassTemplate();
        return {
          .declaration = primary,
          .arguments = primary != nullptr ? primary->getInjectedTemplateArgs(context) : ArrayRef<TemplateArgument>{},
        };
      }

      if (auto const* written = dyn_cast<TemplateSpecializationType>(type); written != nullptr)
      {
        return {
          .declaration = written->getTemplateName().getAsTemplateDecl(),
          .arguments = written->template_arguments(),
        };
      }

      return {};
    }

    // Structural deduction on canonical types, without conversions.
    class Deduction final
    {
    public:
      explicit Deduction(ASTContext const& context)
        : _context{context}
      {
      }

      Bindings const& bindings() const { return _bindings; }

      // Whether a parameter without a binding could still have been deduced.
      bool isIncomplete() const { return _isIncomplete; }

      Match unknown()
      {
        _isIncomplete = true;
        return Match::Unknown;
      }

      Match deduceExactly(QualType pattern, QualType type)
      {
        pattern = canonical(pattern);
        type = canonical(type);

        if (auto const* parameter = dyn_cast<TemplateTypeParmType>(pattern); parameter != nullptr)
        {
          return bind(*parameter, pattern, type);
        }

        if (!pattern->isDependentType())
        {
          return ASTContext::hasSameType(pattern, type) ? Match::Exact : Match::None;
        }

        if (pattern.getQualifiers() != type.getQualifiers())
        {
          return Match::None;
        }

        if (auto const* pointer = dyn_cast<PointerType>(pattern); pointer != nullptr)
        {
          return type->isPointerType() ? deduceExactly(pointer->getPointeeType(), type->getPointeeType()) : Match::None;
        }

        if (auto const* reference = dyn_cast<ReferenceType>(pattern); reference != nullptr)
        {
          return type->getTypeClass() == pattern->getTypeClass()
                   ? deduceExactly(reference->getPointeeType(), type->getPointeeType())
                   : Match::None;
        }

        if (auto const target = templatePattern(pattern, _context); target.declaration != nullptr)
        {
          auto const* record = dyn_cast_or_null<ClassTemplateSpecializationDecl>(type->getAsCXXRecordDecl());
          return record != nullptr ? deduceArguments(target, *record) : Match::None;
        }

        // typename C<T>::type is a non-deduced context.
        return isa<DependentNameType>(pattern) ? Match::Unknown : unknown();
      }

      Match deduceArguments(Pattern const& pattern, ClassTemplateSpecializationDecl const& specialization)
      {
        auto const arguments = specialization.getTemplateArgs().asArray();

        if (!declaresSameEntity(pattern.declaration, specialization.getSpecializedTemplate()))
        {
          return Match::None;
        }

        if (pattern.arguments.size() != arguments.size())
        {
          return unknown();
        }

        auto result = Match::Exact;

        for (auto const& [expected, actual] : llvm::zip(pattern.arguments, arguments))
        {
          result = worse(result, deduceArgument(expected, actual));
        }

        return result;
      }

      Match deduceArgument(TemplateArgument const& pattern, TemplateArgument const& actual)
      {
        if (pattern.getKind() != TemplateArgument::Type || actual.getKind() != TemplateArgument::Type)
        {
          return !pattern.isDependent() && pattern.structurallyEquals(actual) ? Match::Exact : unknown();
        }

        return deduceExactly(pattern.getAsType(), actual.getAsType());
      }

    private:
      Match bind(TemplateTypeParmType const& parameter, QualType pattern, QualType type)
      {
        // const T matches const X as T = X.
        if (!type.getQualifiers().compatiblyIncludes(pattern.getQualifiers(), _context))
        {
          return Match::None;
        }

        type.removeLocalFastQualifiers(pattern.getLocalFastQualifiers());
        auto const [entry, inserted] = _bindings.try_emplace(parameterKey(parameter), type);
        return inserted || ASTContext::hasSameType(entry->second, type) ? Match::Exact : Match::None;
      }

      ASTContext const& _context;
      Bindings _bindings;
      bool _isIncomplete = false;
    };

    struct Argument final
    {
      QualType type;
      bool isLvalue = false;
      bool hasType = true;
    };

    Argument sourceArgument(Expr const* expression)
    {
      auto const* implicit = expression->IgnoreImplicit();
      auto const* construct = dyn_cast<CXXConstructExpr>(implicit);
      auto const* source = expression->IgnoreUnlessSpelledInSource();
      return {
        .type = canonical(source->getType()),
        .isLvalue = source->isLValue(),
        // {args...} has no type.
        .hasType =
          !isa<InitListExpr, CXXStdInitializerListExpr>(implicit) &&
          (construct == nullptr || !construct->isListInitialization() || isa<CXXTemporaryObjectExpr>(construct)),
      };
    }

    struct ArgumentMatch final
    {
      Match match = Match::Unknown;
      // The parameter type without a reference and its qualifiers.
      QualType pattern;
      Qualifiers patternQualifiers;
      bool isLvalueReference = false;
      // What a reference parameter binds to. T&& can also bind to an lvalue.
      bool isReference = false;
      bool bindsRvalue = false;
      Qualifiers qualifiers;
    };

    Match matchPointer(PointerType const& pattern, QualType type, Deduction& deduction, ASTContext const& context)
    {
      if (!type->isPointerType())
      {
        return Match::None;
      }

      auto const expected = canonical(pattern.getPointeeType());
      auto const actual = canonical(type->getPointeeType());
      bool const addsQualifiers = !actual.getQualifiers().compatiblyIncludes(expected.getQualifiers(), context);
      return worse(deduction.deduceExactly(expected,
                                           context.getQualifiedType(actual.getUnqualifiedType(),
                                                                    actual.getQualifiers() + expected.getQualifiers())),
                   addsQualifiers ? Match::Converted : Match::Exact);
    }

    Match matchTemplate(Pattern const& pattern, QualType type, Deduction& deduction)
    {
      auto const* record = type->getAsCXXRecordDecl();

      if (record == nullptr || !record->hasDefinition())
      {
        return record == nullptr ? Match::None : Match::Unknown;
      }

      auto const* specialization = dyn_cast<ClassTemplateSpecializationDecl>(record);
      auto const match = specialization != nullptr ? deduction.deduceArguments(pattern, *specialization) : Match::None;
      auto const* primary = dyn_cast<ClassTemplateDecl>(pattern.declaration);

      // A derived class can also supply the arguments of its base.
      return match == Match::None && (primary == nullptr || hasSpecializedBase(*record, *primary)) ? Match::Unknown
                                                                                                   : match;
    }

    // Matches the types that are left after a reference parameter has been bound.
    Match matchType(QualType pattern, QualType type, bool isReference, Deduction& deduction, ASTContext const& context)
    {
      bool const isQualifiedEnough = !isReference || pattern.isAtLeastAsQualifiedAs(type, context);

      if (!pattern->isDependentType())
      {
        if (isQualifiedEnough && ASTContext::hasSameUnqualifiedType(pattern, type))
        {
          return Match::Exact;
        }

        return canConvertImplicitly(type, pattern) ? Match::Converted : Match::None;
      }

      if (isa<TemplateTypeParmType>(pattern))
      {
        return deduction.deduceExactly(
          pattern, context.getQualifiedType(type.getUnqualifiedType(), type.getQualifiers() + pattern.getQualifiers()));
      }

      // A top-level qualifier of a more specific pattern does not take part in deduction.
      if (!isQualifiedEnough)
      {
        return Match::None;
      }

      pattern = pattern.getUnqualifiedType();
      type = type.getUnqualifiedType();

      if (auto const* pointer = dyn_cast<PointerType>(pattern); pointer != nullptr)
      {
        return matchPointer(*pointer, type, deduction, context);
      }

      auto const target = templatePattern(pattern, context);
      return target.declaration != nullptr ? matchTemplate(target, type, deduction)
                                           : deduction.deduceExactly(pattern, type);
    }

    ArgumentMatch matchArgument(ParmVarDecl const& parameter,
                                Argument const& argument,
                                Deduction& deduction,
                                ASTContext const& context)
    {
      auto const written = canonical(parameter.getType());
      auto const* reference = written->getAs<ReferenceType>();
      auto const pattern = reference != nullptr ? canonical(reference->getPointeeType()) : written;

      auto res = ArgumentMatch{
        .pattern = pattern.getUnqualifiedType(),
        .patternQualifiers = pattern.getQualifiers(),
        .isLvalueReference = written->isLValueReferenceType(),
        .isReference = reference != nullptr,
        .bindsRvalue = written->isRValueReferenceType(),
      };

      if (auto const* pack = dyn_cast<PackExpansionType>(written); pack != nullptr)
      {
        // No argument deduces typename Tags::type..., which libc++ uses to state that CTAD is intended.
        res.match = isa<DependentNameType>(pack->getPattern()) ? Match::None : deduction.unknown();
        return res;
      }

      if (!argument.hasType)
      {
        // Only an array or an initializer list deduces from the elements.
        res.match = pattern->isArrayType() || isInitializerList(pattern) ? deduction.unknown() : Match::Unknown;
        return res;
      }

      if (reference == nullptr)
      {
        auto const type = canonical(context.getAdjustedParameterType(argument.type)).getUnqualifiedType();
        res.match = matchType(res.pattern, type, false, deduction, context);
        return res;
      }

      if (auto const* parameterType = dyn_cast<TemplateTypeParmType>(pattern);
          res.bindsRvalue && parameterType != nullptr && !pattern.hasQualifiers() &&
          (parameterType->getDepth() > 0 || isa<CXXDeductionGuideDecl>(parameter.getDeclContext())))
      {
        // U&& accepts both value categories; U names a reference for an lvalue.
        res.bindsRvalue = !argument.isLvalue;
        res.qualifiers = argument.type.getQualifiers();
        res.match = deduction.deduceExactly(
          pattern, argument.isLvalue ? context.getLValueReferenceType(argument.type) : argument.type);
        return res;
      }

      bool const bindsRvalues = res.bindsRvalue || (pattern.isConstQualified() && !pattern.isVolatileQualified());

      if (argument.isLvalue ? res.bindsRvalue : !bindsRvalues)
      {
        res.match = Match::None;
        return res;
      }

      res.qualifiers = pattern.getQualifiers() + argument.type.getQualifiers();
      res.match = matchType(pattern, argument.type, true, deduction, context);
      return res;
    }

    struct Candidate final
    {
      FunctionDecl const* function = nullptr;
      // The parameters that the arguments must determine, and where they lead.
      ArrayRef<NamedDecl const*> parameters;
      ArrayRef<TemplateArgument> result;
    };

    // Whether the deduced arguments name the given specialization.
    Match matchSpecialization(Candidate const& candidate,
                              ClassTemplateSpecializationDecl const& specialization,
                              Deduction& deduction)
    {
      auto const actual = specialization.getTemplateArgs().asArray();

      if (candidate.result.size() != actual.size())
      {
        return Match::Unknown;
      }

      for (auto const* parameter : candidate.parameters)
      {
        auto const* type = dyn_cast<TemplateTypeParmDecl>(parameter);

        if (type == nullptr || type->isParameterPack())
        {
          return Match::Unknown;
        }

        bool const isDeduced = deduction.bindings().contains({type->getDepth(), type->getIndex()});

        if (!isDeduced && !type->hasDefaultArgument())
        {
          return deduction.isIncomplete() ? Match::Unknown : Match::None;
        }
      }

      auto result = Match::Exact;

      for (auto const& [expected, argument] : llvm::zip(candidate.result, actual))
      {
        auto const* parameter = expected.getKind() == TemplateArgument::Type
                                  ? dyn_cast<TemplateTypeParmType>(canonical(expected.getAsType()))
                                  : nullptr;

        if (parameter != nullptr && !deduction.bindings().contains(parameterKey(*parameter)))
        {
          auto const* declaration = parameter->getIndex() < candidate.parameters.size()
                                      ? dyn_cast<TemplateTypeParmDecl>(candidate.parameters[parameter->getIndex()])
                                      : nullptr;
          result = worse(result,
                         declaration != nullptr && declaration->hasDefaultArgument()
                           ? deduction.deduceArgument(declaration->getDefaultArgument().getArgument(), argument)
                           : Match::Unknown);
          continue;
        }

        result = worse(result, deduction.deduceArgument(expected, argument));
      }

      return result == Match::None ? Match::Converted : result;
    }

    enum class Order : std::uint8_t
    {
      More,
      Equal,
      Less,
      Unknown,
    };

    // Compares the patterns of two templates. Each template parameter stands for one type in all of them.
    class Renaming final
    {
    public:
      explicit Renaming(ASTContext const& context)
        : _context{context}
      {
      }

      // A bare T accepts whatever a pattern such as T* or Box<T> accepts.
      bool acceptsOther(TemplateTypeParmType const& bare, QualType other) { return tryBind(_names, bare, other); }

      bool isAcceptedByOther(QualType pattern, TemplateTypeParmType const& bare)
      {
        return tryBind(_originals, bare, pattern);
      }

      // Whether the patterns differ only in the names of their template parameters.
      bool matches(QualType pattern, QualType other)
      {
        if (!pattern->isDependentType() || pattern.getQualifiers() != other.getQualifiers())
        {
          return pattern == other;
        }

        if (auto const* own = dyn_cast<TemplateTypeParmType>(pattern); own != nullptr)
        {
          // (T, T) is more specialized than (T, U).
          auto const* theirs = dyn_cast<TemplateTypeParmType>(other);
          return theirs != nullptr && acceptsOther(*own, other) && isAcceptedByOther(pattern, *theirs);
        }

        if (pattern->isPointerType() || pattern->isReferenceType())
        {
          return pattern->getTypeClass() == other->getTypeClass() &&
                 matches(canonical(pattern->getPointeeType()), canonical(other->getPointeeType()));
        }

        auto const own = templatePattern(pattern, _context);
        auto const theirs = templatePattern(other, _context);
        return own.declaration != nullptr && declaresSameEntity(own.declaration, theirs.declaration) &&
               own.arguments.size() == theirs.arguments.size() &&
               llvm::all_of(llvm::zip(own.arguments, theirs.arguments),
                            [this](auto const& pair)
                            {
                              auto const& [left, right] = pair;
                              return left.getKind() == TemplateArgument::Type &&
                                     right.getKind() == TemplateArgument::Type &&
                                     matches(canonical(left.getAsType()), canonical(right.getAsType()));
                            });
      }

    private:
      static bool tryBind(Bindings& bindings, TemplateTypeParmType const& parameter, QualType type)
      {
        type = type.getUnqualifiedType();
        return bindings.try_emplace(parameterKey(parameter), type).first->second == type;
      }

      ASTContext const& _context;
      Bindings _names;
      Bindings _originals;
    };

    // Between references to the same pattern, T& is more specialized than T&&, and T const& more than T&.
    Order compareReferences(ArgumentMatch const& match, ArgumentMatch const& other)
    {
      if (!match.isReference || !other.isReference)
      {
        return Order::Equal;
      }

      if (match.isLvalueReference != other.isLvalueReference)
      {
        return match.isLvalueReference ? Order::More : Order::Less;
      }

      if (match.patternQualifiers == other.patternQualifiers)
      {
        return Order::Equal;
      }

      if (match.patternQualifiers.isStrictSupersetOf(other.patternQualifiers))
      {
        return Order::More;
      }

      return other.patternQualifiers.isStrictSupersetOf(match.patternQualifiers) ? Order::Less : Order::Unknown;
    }

    // Whether overload resolution prefers the first match for some argument and never the second.
    bool isBetter(ArrayRef<ArgumentMatch> matches, ArrayRef<ArgumentMatch> others, bool& isTie)
    {
      isTie = true;

      for (auto const& [own, other] : llvm::zip(matches, others))
      {
        if (own.match > Match::Converted || other.match == Match::Unknown ||
            (own.match == Match::Converted && other.match == Match::Exact))
        {
          isTie = false;
          return false;
        }

        if (own.match != other.match)
        {
          isTie = false;
          continue;
        }

        // Conversions to different types can rank differently.
        if (own.match == Match::Converted && own.pattern != other.pattern)
        {
          isTie = false;
          return false;
        }

        if (!own.isReference || !other.isReference)
        {
          continue;
        }

        if (own.bindsRvalue != other.bindsRvalue)
        {
          if (!own.bindsRvalue)
          {
            isTie = false;
            return false;
          }

          isTie = false;
          continue;
        }

        if (own.qualifiers != other.qualifiers)
        {
          isTie = false;

          if (!other.qualifiers.isStrictSupersetOf(own.qualifiers))
          {
            return false;
          }
        }
      }

      return !isTie;
    }

    // What selecting a constructor or guide would mean for the code.
    enum class Outcome : std::uint8_t
    {
      Same,
      // It deduces the specialization in use, but might not be viable.
      Skippable,
      Different,
    };

    // A constructor or guide that accepts the arguments.
    struct Contender final
    {
      SmallVector<ArgumentMatch, 4> matches;
      Outcome outcome = Outcome::Different;
      bool isTemplate = false;
      bool isGuide = false;
      // Whether the types of the parameters determine all template parameters.
      bool usesAllParameters = false;
    };

    // The partial ordering of function templates, for parameters that are a bare T or equal patterns.
    Order compareSpecialization(Contender const& contender, Contender const& rival, ASTContext const& context)
    {
      auto renaming = Renaming{context};
      bool isMore = false;
      bool isLess = false;

      for (auto const& [match, other] : llvm::zip_equal(contender.matches, rival.matches))
      {
        auto const* own = dyn_cast<TemplateTypeParmType>(match.pattern);
        auto const* theirs = dyn_cast<TemplateTypeParmType>(other.pattern);
        bool isComparable = false;

        if (own != nullptr && theirs == nullptr)
        {
          isLess = true;
          isComparable = renaming.acceptsOther(*own, other.pattern);
        }
        else if (own == nullptr && theirs != nullptr)
        {
          isMore = true;
          isComparable = renaming.isAcceptedByOther(match.pattern, *theirs);
        }
        else
        {
          isComparable = renaming.matches(match.pattern, other.pattern);
          auto const order = compareReferences(match, other);
          isMore |= order == Order::More;
          isLess |= order == Order::Less;
          // Clang ignores this rule if a function template does not use all of its template parameters.
          isComparable &= order == Order::Equal ||
                          (order != Order::Unknown && contender.usesAllParameters && rival.usesAllParameters);
        }

        if (!isComparable)
        {
          return Order::Unknown;
        }
      }

      if (isMore && isLess)
      {
        return Order::Unknown;
      }

      if (isMore)
      {
        return Order::More;
      }

      return isLess ? Order::Less : Order::Equal;
    }

    // Whether overload resolution certainly prefers the contender.
    bool isPreferred(Contender const& contender, Contender const& other, ASTContext const& context)
    {
      bool isTie = false;

      if (isBetter(contender.matches, other.matches, isTie))
      {
        return true;
      }

      if (!isTie || contender.isTemplate != other.isTemplate)
      {
        return isTie && !contender.isTemplate;
      }

      if (contender.isTemplate && other.isTemplate)
      {
        if (auto const order = compareSpecialization(contender, other, context); order != Order::Equal)
        {
          return order == Order::More;
        }
      }

      return contender.isGuide && !other.isGuide;
    }

    class CandidateQuery final
    {
    public:
      explicit CandidateQuery(Construction const& construction)
        : _construction{construction}
        , _primary{*construction.specialization.getSpecializedTemplate()}
        , _context{construction.specialization.getASTContext()}
      {
        // Initializer-list constructors compete only with each other.
        if (auto const* list = construction.expression.isStdInitListInitialization()
                                 ? dyn_cast<CXXStdInitializerListExpr>(construction.arguments.front()->IgnoreImplicit())
                                 : nullptr;
            list != nullptr)
        {
          _elements = dyn_cast<InitListExpr>(list->getSubExpr()->IgnoreImplicit());
        }
      }

      bool canDeduceSpecialization()
      {
        auto const* definition = _primary.getTemplatedDecl()->getDefinition();

        if (definition == nullptr || !tryCollectConstructors(*definition) || !tryCollectGuides())
        {
          return false;
        }

        // If the preferred one is not viable, the next one has to give the same result.
        while (!_contenders.empty())
        {
          auto const* const best = llvm::find_if(
            _contenders,
            [this](Contender const& contender)
            {
              return llvm::all_of(_contenders,
                                  [this, &contender](Contender const& other)
                                  { return &other == &contender || isPreferred(contender, other, _context); });
            });

          if (best == _contenders.end() || best->outcome != Outcome::Skippable)
          {
            return best != _contenders.end() && best->outcome == Outcome::Same;
          }

          _contenders.erase(best);
        }

        return false;
      }

    private:
      bool tryCollectConstructors(CXXRecordDecl const& definition)
      {
        auto const result = _primary.getInjectedTemplateArgs(_context);
        auto const parameters = llvm::to_vector_of<NamedDecl const*, 4>(*_primary.getTemplateParameters());

        // C++23 also deduces from inherited constructors.
        if (_context.getLangOpts().CPlusPlus23 &&
            llvm::any_of(definition.decls(),
                         [](Decl const* declaration)
                         {
                           return isa<UsingDecl, UnresolvedUsingValueDecl>(declaration) &&
                                  cast<NamedDecl>(declaration)->getDeclName().getNameKind() ==
                                    DeclarationName::CXXConstructorName;
                         }))
        {
          return false;
        }

        for (auto const* declaration : definition.decls())
        {
          auto const* constructorTemplate = dyn_cast<FunctionTemplateDecl>(declaration);
          auto const* constructor = dyn_cast<CXXConstructorDecl>(
            constructorTemplate != nullptr ? constructorTemplate->getTemplatedDecl() : declaration);

          if (constructor != nullptr && !constructor->isImplicit())
          {
            collect({.function = constructor, .parameters = parameters, .result = result});
          }
        }

        return true;
      }

      bool tryCollectGuides()
      {
        auto guides = SmallVector<CXXDeductionGuideDecl const*, 4>{};

        for (auto const* declaration :
             _primary.getDeclContext()->getRedeclContext()->lookup(_context.DeclarationNames.getCXXDeductionGuideName(
               _construction.specialization.getSpecializedTemplate())))
        {
          if (auto const* guide = dyn_cast_or_null<CXXDeductionGuideDecl>(declaration->getAsFunction());
              guide != nullptr && !guide->isImplicit())
          {
            guides.push_back(guide);
          }
        }

        // Braces prefer an initializer list, even if it converts the elements.
        if (_elements == nullptr && _construction.expression.isListInitialization() &&
            llvm::any_of(
              guides,
              [](CXXDeductionGuideDecl const* guide)
              { return guide->getNumParams() != 0 && isInitializerList(guide->getParamDecl(0)->getType()); }))
        {
          return false;
        }

        for (auto const* guide : guides)
        {
          auto const* guideTemplate = guide->getDescribedFunctionTemplate();
          auto const parameters = guideTemplate != nullptr
                                    ? llvm::to_vector_of<NamedDecl const*, 4>(*guideTemplate->getTemplateParameters())
                                    : SmallVector<NamedDecl const*, 4>{};
          auto const type = canonical(guide->getReturnType());
          auto const* concrete = dyn_cast_or_null<ClassTemplateSpecializationDecl>(type->getAsCXXRecordDecl());
          collect({
            .function = guide,
            .parameters = parameters,
            .result =
              concrete != nullptr ? concrete->getTemplateArgs().asArray() : templatePattern(type, _context).arguments,
          });
        }

        return true;
      }

      void collect(Candidate const& candidate)
      {
        auto const& function = *candidate.function;

        if (auto const argumentCount = _construction.arguments.size();
            function.getMinRequiredArguments() > argumentCount ||
            (function.getNumParams() < argumentCount && !function.isVariadic() &&
             (function.getNumParams() == 0 || !function.parameters().back()->isParameterPack())) ||
            (_elements != nullptr &&
             (function.getNumParams() == 0 || !isInitializerList(function.getParamDecl(0)->getType()))))
        {
          return;
        }

        auto deduction = Deduction{_context};
        auto matches = matchArguments(function, deduction);

        if (llvm::any_of(matches, [](auto const& match) { return match.match == Match::None; }))
        {
          return;
        }

        auto const* functionTemplate = function.getDescribedFunctionTemplate();
        auto const parameterCount =
          candidate.parameters.size() + (isa<CXXConstructorDecl>(function) && functionTemplate != nullptr
                                           ? functionTemplate->getTemplateParameters()->size()
                                           : 0);
        bool const usesAllParameters = deduction.bindings().size() == parameterCount;
        auto const result = matchSpecialization(candidate, _construction.specialization, deduction);

        // A parameter without an argument or a default makes it unusable.
        if (result == Match::None)
        {
          return;
        }

        auto const* guide = dyn_cast<CXXDeductionGuideDecl>(&function);
        auto outcome = Outcome::Different;

        if (_construction.isConstructorDeducible && declaresSameEntity(&function, &_construction.constructor))
        {
          outcome = Outcome::Same;
        }
        else if (result == Match::Exact)
        {
          outcome = outcomeOf(function, deduction, candidate.parameters);
        }

        _contenders.push_back({
          .matches = std::move(matches),
          .outcome = outcome,
          .isTemplate = guide == nullptr || functionTemplate != nullptr,
          .isGuide = guide != nullptr,
          .usesAllParameters = usesAllParameters,
        });
      }

      Outcome outcomeOf(FunctionDecl const& function,
                        Deduction const& deduction,
                        ArrayRef<NamedDecl const*> parameters) const
      {
        auto const* guide = dyn_cast<CXXDeductionGuideDecl>(&function);
        auto const* constructor = dyn_cast<CXXConstructorDecl>(&function);
        auto const specifier = guide != nullptr ? guide->getExplicitSpecifier() : constructor->getExplicitSpecifier();

        // Deduction ignores access and, in = {...}, explicit. The initialization then fails.
        if (function.isDeleted() || (constructor != nullptr && constructor->getAccess() != AS_public) ||
            (!_construction.isDirect && specifier.getKind() != ExplicitSpecKind::ResolvedFalse))
        {
          return Outcome::Different;
        }

        // Constraints and default template arguments, which can fail to substitute, are not
        // evaluated. The defaults of standard guides fit the types that their classes accept.
        // A guide only takes part in deductions below it.
        auto const* functionTemplate = function.getDescribedFunctionTemplate();
        auto constraints = SmallVector<AssociatedConstraint, 4>{};
        functionTemplate != nullptr ? functionTemplate->getAssociatedConstraints(constraints)
                                    : function.getAssociatedConstraints(constraints);
        bool const isCertain =
          constraints.empty() && (constructor == nullptr || functionTemplate == nullptr) &&
          _context.getSourceManager().isBeforeInTranslationUnit(
            function.getLocation(), _construction.expression.getBeginLoc()) &&
          (function.isInStdNamespace() ||
           llvm::all_of(parameters,
                        [&deduction](NamedDecl const* parameter)
                        {
                          auto const* type = dyn_cast<TemplateTypeParmDecl>(parameter);
                          return type != nullptr && deduction.bindings().contains({type->getDepth(), type->getIndex()});
                        }));
        return isCertain ? Outcome::Same : Outcome::Skippable;
      }

      SmallVector<ArgumentMatch, 4> matchArguments(FunctionDecl const& function, Deduction& deduction) const
      {
        auto matches = SmallVector<ArgumentMatch, 4>{};

        if (_elements != nullptr)
        {
          auto const element = initializerListElement(function.getParamDecl(0)->getType());

          for (auto const* input : _elements->inits())
          {
            auto const argument = sourceArgument(input);

            if (!argument.hasType)
            {
              matches.push_back({.match = deduction.unknown(), .pattern = element});
              continue;
            }

            auto const type = argument.type.getUnqualifiedType();
            auto match = deduction.deduceExactly(element, type);

            if (match == Match::None && !element->isDependentType() && canConvertImplicitly(type, element))
            {
              match = Match::Converted;
            }

            matches.push_back({.match = match, .pattern = element});
          }

          return matches;
        }

        for (auto const& [index, input] : llvm::enumerate(_construction.arguments))
        {
          matches.push_back(index < function.getNumParams()
                              ? matchArgument(*function.getParamDecl(index), sourceArgument(input), deduction, _context)
                              : ArgumentMatch{});
        }

        return matches;
      }

      Construction const& _construction;
      ClassTemplateDecl const& _primary;
      ASTContext const& _context;
      InitListExpr const* _elements = nullptr;
      SmallVector<Contender, 8> _contenders;
    };
  } // namespace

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

  bool canDeduceSpecialization(Construction const& construction)
  {
    return CandidateQuery{construction}.canDeduceSpecialization();
  }
} // namespace clang::tidy::aobus
