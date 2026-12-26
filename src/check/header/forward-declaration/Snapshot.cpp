// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "Snapshot.h"

#include "ExpressionSorter.h"
#include "analysis/ClassFinder.h"
#include "analysis/Declarations.h"
#include "analysis/SemaQuery.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Attr.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/ExprConcepts.h>
#include <clang/AST/PrettyPrinter.h>
#include <clang/AST/RecordLayout.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <clang/Sema/Sema.h>
#include <clang/Sema/TemplateDeduction.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLForwardCompat.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/ADT/StringMap.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace clang::tidy::aobus
{
  namespace
  {
    constexpr std::uint32_t kDecimal = 10;
    constexpr std::uint32_t kMaxNameLength = 10000;

    // Finds the types that the source of a declaration names, and those of its variables and functions.
    //
    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    class TypeVisitor final : public RecursiveASTVisitor<TypeVisitor>
    {
    public:
      explicit TypeVisitor(ClassFinder& finder)
        : _finder{finder}
      {
      }

      bool VisitTypeLoc(TypeLoc type)
      {
        _finder.visit(type.getType());
        return true;
      }

      bool VisitValueDecl(ValueDecl* value)
      {
        _finder.visit(value->getType());
        return true;
      }

    private:
      ClassFinder& _finder;
    };

    // Where the program has a declaration from.
    enum class Source : std::uint8_t
    {
      MainFile,
      OtherFile,
      Instantiation,
    };

    class Describer final
    {
    public:
      Describer(Sema& sema, ArrayRef<std::string> classNames, Extent extent)
        : _sema{sema}
        , _context{sema.getASTContext()}
        , _sources{_context.getSourceManager()}
        , _policy{_context.getPrintingPolicy()}
        , _classNames{classNames}
        , _extent{extent}
      {
        _policy.SuppressInlineNamespace = llvm::to_underlying(PrintingPolicy::SuppressInlineNamespaceMode::None);
      }

      Snapshot take()
      {
        auto const& unit = *_context.getTranslationUnitDecl();
        describeMembers(unit, Source::MainFile);

        // Others can use the classes that these files only name.
        auto const addNamedClass = [this](CXXRecordDecl const& record, bool /*isPointee*/)
        {
          if (auto const* specialization = dyn_cast<ClassTemplateSpecializationDecl>(&record);
              specialization != nullptr && _specializations.insert(specialization).second)
          {
            addOrigin(*specialization);
          }
        };
        auto finder = ClassFinder{addNamedClass};
        auto types = TypeVisitor{finder};

        for (auto* declaration : unit.decls())
        {
          if (!declaration->isImplicit() && isIncluded(*declaration))
          {
            addDecidingExpressions(*declaration);
            types.TraverseDecl(declaration);
          }
        }

        return std::move(_result);
      }

    private:
      // The number of types in the name, up to the limit. Nested types can share their arguments, as in pair<T, T>, and
      // each level then doubles the length.
      std::uint32_t lengthOf(QualType type)
      {
        type = type.getCanonicalType();

        std::uint32_t length = 1;

        // This also ends the search if a type contains itself.
        if (auto const [known, isNew] = _lengths.insert({type.getAsOpaquePtr(), length}); !isNew)
        {
          return known->second;
        }

        forEachComponent(type,
                         [&](QualType component, bool /*isPointee*/)
                         { length = std::min(length + lengthOf(component), kMaxNameLength); });
        _lengths[type.getAsOpaquePtr()] = length;
        return length;
      }

      bool canName(QualType type)
      {
        bool const isShort = type.isNull() || lengthOf(type) < kMaxNameLength;
        _result.isComplete = _result.isComplete && isShort;
        return isShort;
      }

      std::string nameOf(QualType type)
      {
        if (type.isNull() || !canName(type))
        {
          return {};
        }

        auto& name = _names[type.getCanonicalType().getAsOpaquePtr()];

        if (name.empty())
        {
          name = type.getCanonicalType().getAsString(_policy);
        }

        return name;
      }

      // Clang writes the same dependent operator inside decltype in one of two ways, see describe().
      std::string describeType(QualType type)
      {
        return _isLenient && !type.isNull() && type->isDependentType() ? "dependent" : nameOf(type);
      }

      std::string nameOf(NamedDecl const& declaration)
      {
        auto const* value = dyn_cast<ValueDecl>(&declaration);
        bool isShort = value == nullptr || canName(value->getType());
        forEachTypeArgument(declaration, [&](QualType argument) { isShort = isShort && canName(argument); });

        if (!isShort)
        {
          return {};
        }

        auto name = std::string{};
        auto stream = llvm::raw_string_ostream{name};
        declaration.getNameForDiagnostic(stream, _policy, true);
        return name;
      }

      std::string signatureOf(NamedDecl const& declaration)
      {
        auto const* value = dyn_cast<ValueDecl>(&declaration);
        return nameOf(declaration) + ' ' + (value != nullptr ? nameOf(value->getType()) : std::string{});
      }

      std::string const& identityOf(NamedDecl const& declaration)
      {
        if (auto const known = _identities.find(&declaration); known != _identities.end())
        {
          return known->second;
        }

        return _identities[&declaration] = signatureOf(declaration) + " @" + stablePlaceOf(declaration);
      }

      // The latest declaration of a function depends on what else the program includes.
      std::string stablePlaceOf(NamedDecl const& declaration) const
      {
        if (auto const* function = dyn_cast<FunctionDecl>(&declaration); function != nullptr)
        {
          return originOf(*function);
        }

        if (auto const* parameter = dyn_cast<ParmVarDecl>(&declaration); parameter != nullptr)
        {
          return std::to_string(parameter->getFunctionScopeDepth()) + '.' +
                 std::to_string(parameter->getFunctionScopeIndex());
        }

        return placeOf(declaration.getLocation());
      }

      bool isInMainFile(Decl const& declaration) const
      {
        return _sources.isInMainFile(_sources.getExpansionLoc(declaration.getLocation()));
      }

      bool isIncluded(Decl const& declaration) const
      {
        if (isInMainFile(declaration) || _extent == Extent::MainFile)
        {
          return isInMainFile(declaration);
        }

        // The program can specialize a template of the standard library.
        auto const* space = dyn_cast<NamespaceDecl>(&declaration);
        return !_sources.isInSystemHeader(declaration.getLocation()) ||
               (!isFromStd(declaration) && (space == nullptr || !space->isStdNamespace()));
      }

      bool canLookIntoClass(NamedDecl const& specialization)
      {
        auto const name = nameOf(specialization);
        return llvm::any_of(
          _classNames, [&](std::string const& className) { return StringRef{name}.contains(className); });
      }

      // Whether the type names a class or an enumeration from outside the standard library.
      bool containsForeignType(QualType type)
      {
        type = type.getCanonicalType();
        auto const* tag = type->getAsTagDecl();
        bool isForeign = tag != nullptr && !isFromStd(*tag);

        // This also ends the search if a type contains itself.
        if (auto const [known, isNew] = _foreignTypes.insert({type.getAsOpaquePtr(), isForeign}); !isNew)
        {
          return known->second;
        }

        forEachComponent(type,
                         [&](QualType component, bool /*isPointee*/)
                         { isForeign = isForeign || containsForeignType(component); });
        _foreignTypes[type.getAsOpaquePtr()] = isForeign;
        return isForeign;
      }

      // A template of the standard library can use the operators of its arguments, which any file can declare.
      bool canUseOtherFile(NamedDecl const& specialization)
      {
        bool canUse = false;

        if (_extent == Extent::AllFiles)
        {
          forEachTypeArgument(
            specialization, [&](QualType argument) { canUse = canUse || containsForeignType(argument); });
        }

        return canUse;
      }

      void describe(raw_ostream& out, NamedDecl const* declaration)
      {
        if (declaration != nullptr)
        {
          out << " ->" << identityOf(*declaration);
        }
      }

      void describeValue(raw_ostream& out, Expr const& expression) const
      {
        if (auto result = Expr::EvalResult{};
            !expression.isValueDependent() && expression.EvaluateAsRValue(result, _context))
        {
          result.Val.printPretty(out << " =", _context, expression.getType());
        }
      }

      // For a pointer to an incomplete class, each object file gets its own std::type_info.
      void describeTypeInfo(raw_ostream& out, CXXTypeidExpr const& expression)
      {
        auto type = expression.isTypeOperand() ? expression.getTypeOperandSourceInfo()->getType()
                                               : expression.getExprOperand()->getType();
        out << ' ' << nameOf(type);

        for (; !type->getPointeeType().isNull(); type = type->getPointeeType())
        {
          if (auto const* member = type->getAs<MemberPointerType>();
              member != nullptr && !type->isDependentType() && !member->getMostRecentCXXRecordDecl()->hasDefinition())
          {
            out << " incomplete";
          }
        }

        out << (type->isIncompleteType() ? " incomplete" : "");
      }

      // What the kind and type of an expression and its operands do not tell.
      void describeDetails(raw_ostream& out, Expr const& expression)
      {
        if (auto const* cast = dyn_cast<CastExpr>(&expression); cast != nullptr)
        {
          out << ' ' << cast->getCastKindName();
        }
        else if (auto const* binary = dyn_cast<BinaryOperator>(&expression); binary != nullptr)
        {
          out << ' ' << llvm::to_underlying(binary->getOpcode());
        }
        else if (auto const* unary = dyn_cast<UnaryOperator>(&expression); unary != nullptr)
        {
          out << ' ' << llvm::to_underlying(unary->getOpcode());
        }
        else if (auto const* literal = dyn_cast<StringLiteral>(&expression); literal != nullptr)
        {
          out.write_escaped(literal->getBytes());
        }
        else if (auto const* reference = dyn_cast<DeclRefExpr>(&expression); reference != nullptr)
        {
          describe(out, reference->getDecl());
        }
        else if (auto const* member = dyn_cast<MemberExpr>(&expression); member != nullptr)
        {
          describe(out, member->getMemberDecl());
        }
        else if (auto const* construct = dyn_cast<CXXConstructExpr>(&expression); construct != nullptr)
        {
          describe(out, construct->getConstructor());
        }
        else if (auto const* allocation = dyn_cast<CXXNewExpr>(&expression); allocation != nullptr)
        {
          describe(out, allocation->getOperatorNew());
          describe(out, allocation->getOperatorDelete());
        }
        else if (auto const* deletion = dyn_cast<CXXDeleteExpr>(&expression); deletion != nullptr)
        {
          // An incomplete class loses its destructor call. In a template, the operand can still be anything.
          auto const type = deletion->getDestroyedType();
          describe(out, deletion->getOperatorDelete());
          out << (!type.isNull() && type->isIncompleteType() ? " incomplete" : "");
        }
        else if (auto const* query = dyn_cast<CXXTypeidExpr>(&expression); query != nullptr)
        {
          describeTypeInfo(out, *query);
        }
        else if (auto const* argument = dyn_cast<CXXDefaultArgExpr>(&expression); argument != nullptr)
        {
          describe(out, argument->getExpr());
        }
        else if (auto const* initializer = dyn_cast<CXXDefaultInitExpr>(&expression); initializer != nullptr)
        {
          describe(out, initializer->getExpr());
        }
        else if (isa<UnaryExprOrTypeTraitExpr,
                     TypeTraitExpr,
                     ArrayTypeTraitExpr,
                     ExpressionTraitExpr,
                     RequiresExpr,
                     ConceptSpecializationExpr,
                     CXXNoexceptExpr,
                     IntegerLiteral,
                     FloatingLiteral,
                     CharacterLiteral,
                     CXXBoolLiteralExpr>(expression))
        {
          describeValue(out, expression);
        }
      }

      void describe(raw_ostream& out, Stmt const* statement)
      {
        out << '(';

        // Clang represents a dependent operator in one of two ways. This depends on whether it knows any overload.
        if (auto const* expression = dyn_cast_or_null<Expr>(statement);
            _isLenient && expression != nullptr && expression->isTypeDependent())
        {
          for (auto const* child : expression->children())
          {
            if (child != nullptr && !isa<UnresolvedLookupExpr>(child))
            {
              describe(out, child);
            }
          }
        }
        // The text of __PRETTY_FUNCTION__ depends on which declaration Clang has instantiated.
        else if (isa_and_present<PredefinedExpr>(statement))
        {
          out << statement->getStmtClassName();
        }
        else if (statement != nullptr)
        {
          out << statement->getStmtClassName();

          if (expression != nullptr)
          {
            out << ' ' << describeType(expression->getType()) << ' ' << llvm::to_underlying(expression->getValueKind());
            describeDetails(out, *expression);
          }

          if (auto const* lambda = dyn_cast<LambdaExpr>(statement); lambda != nullptr)
          {
            describeMembers(*lambda->getLambdaClass(), Source::Instantiation);
          }
          else if (auto const* declarations = dyn_cast<DeclStmt>(statement); declarations != nullptr)
          {
            describeLocalClasses(*declarations);
          }

          for (auto const* child : statement->children())
          {
            describe(out, child);
          }
        }

        out << ')';
      }

      // The declarations do not show everything that these select, such as the overload that a bit-field uses.
      void addDecidingExpressions(Decl& declaration)
      {
        _isLenient = !isInMainFile(declaration);
        auto& entries = _isLenient ? _result.others : _result.declarations;
        auto const add = [this, &entries](Expr const& expression)
        {
          auto text = std::string{};
          auto out = llvm::raw_string_ostream{text};
          describe(out, &expression);
          describeValue(out, expression);
          addText(entries, "expression at " + placeOf(expression.getBeginLoc()), text);
        };
        auto const ignorePlace = [](SourceLocation /*place*/) {};
        ExpressionSorter{{.onDecidingExpression = add, .onOrdinaryPlace = ignorePlace}}.TraverseDecl(&declaration);
      }

      void describeLocalClasses(DeclStmt const& statement)
      {
        for (auto const* declaration : statement.decls())
        {
          if (auto const* record = dyn_cast<CXXRecordDecl>(declaration); record != nullptr)
          {
            addClass(*record, Source::Instantiation);
          }
        }
      }

      std::string placeOf(SourceLocation location) const
      {
        return _sources.getExpansionLoc(location).printToString(_sources);
      }

      template<class Declaration>
      std::string placeOf(Declaration const& declaration) const
      {
        auto const* definition = declaration.getDefinition();
        auto const* place = definition != nullptr ? definition : declaration.getCanonicalDecl();
        return placeOf(place->getLocation());
      }

      std::string originOf(FunctionDecl const& function) const
      {
        // Clang declares a builtin function at its first use.
        if (function.getBuiltinID() != 0 || function.isImplicit())
        {
          return {};
        }

        auto const* pattern = function.getTemplateInstantiationPattern();
        auto const* primary = function.getPrimaryTemplate();
        bool const isExplicit = function.getTemplateSpecializationKind() == TSK_ExplicitSpecialization;
        auto const* general = primary != nullptr && !isExplicit ? primary->getTemplatedDecl() : &function;
        return placeOf(pattern != nullptr ? *pattern : *general);
      }

      // Empty if the class has no definition. Then its use is an error instead of another meaning.
      std::string originOf(ClassTemplateSpecializationDecl const& specialization) const
      {
        bool const isUndefined = specialization.isExplicitSpecialization() && specialization.getDefinition() == nullptr;
        return isUndefined ? std::string{} : candidatesFor<ClassTemplatePartialSpecializationDecl>(specialization);
      }

      std::string originOf(VarTemplateSpecializationDecl const& specialization) const
      {
        return candidatesFor<VarTemplatePartialSpecializationDecl>(specialization);
      }

      // All templates that fit. The most specialized one of them becomes the class or variable.
      template<class PartialSpecialization, class Specialization>
      std::string candidatesFor(Specialization const& specialization) const
      {
        if (specialization.isExplicitSpecialization())
        {
          return placeOf(specialization);
        }

        auto const& pattern = *specialization.getSpecializedTemplate();
        auto partials = SmallVector<PartialSpecialization*, 4>{};
        pattern.getPartialSpecializations(partials);
        auto places = std::set<std::string>{};

        if (pattern.getTemplatedDecl()->getDefinition() != nullptr)
        {
          places.insert(placeOf(*pattern.getTemplatedDecl()));
        }

        auto const query = SemaQuery{_sema, DynTypedNode::create(*_context.getTranslationUnitDecl())};

        for (auto* partial : partials)
        {
          auto info = sema::TemplateDeductionInfo{specialization.getLocation()};

          if (_sema.DeduceTemplateArguments(partial, specialization.getTemplateArgs().asArray(), info) ==
              TemplateDeductionResult::Success)
          {
            places.insert(placeOf(*partial));
          }
        }

        return llvm::join(places, "\n");
      }

      // Another file can supply a specialization. Without it, Clang falls back to a more general template. This also
      // describes what Clang would select if nothing needs the definition yet.
      template<class Declaration>
      void addOrigin(Declaration const& specialization)
      {
        if (auto const origin = originOf(specialization); !origin.empty())
        {
          addText(_result.others, "origin of " + signatureOf(specialization), origin);
        }
      }

      void addText(Snapshot::Entries& entries, std::string const& key, StringRef text) const
      {
        entries[key].insert(_extent == Extent::MainFile ? text.str() : llvm::utohexstr(llvm::xxh3_64bits(text)));
      }

      void add(NamedDecl const& declaration, Source source, std::string const& text)
      {
        auto const kind = std::string{declaration.getDeclKindName()} + ' ';

        // Another file can select one of several definitions by a macro.
        if (source == Source::OtherFile)
        {
          bool const isDefinition = !isa<TypedefNameDecl, EnumConstantDecl>(declaration);
          addText(_result.others,
                  kind + signatureOf(declaration),
                  text + (isDefinition ? placeOf(declaration.getLocation()) : std::string{}));
        }
        else
        {
          addText(
            source == Source::MainFile ? _result.declarations : _result.others, kind + identityOf(declaration), text);
        }
      }

      void addFunction(FunctionDecl const& function, Source source)
      {
        auto text = std::string{};
        auto out = llvm::raw_string_ostream{text};
        out << (function.isDeleted() ? "deleted " : "") << (function.isConstexpr() ? "constexpr " : "");

        for (auto const* parameter : function.parameters())
        {
          if (parameter->hasDefaultArg() && !parameter->hasUninstantiatedDefaultArg() &&
              !parameter->hasUnparsedDefaultArg())
          {
            describe(out, parameter->getDefaultArg());
          }
        }

        if (auto const* constructor = dyn_cast<CXXConstructorDecl>(&function); constructor != nullptr)
        {
          for (auto const* initializer : constructor->inits())
          {
            describe(out, initializer->getInit());
          }
        }

        auto const* body = function.isThisDeclarationADefinition() ? function.getBody() : nullptr;
        describe(out, body);

        if (body != nullptr && !function.isTemplated())
        {
          auto const recordHook = [&](char const* kind, auto const* attribute)
          {
            if (attribute != nullptr)
            {
              _result.lifetimeEffects.push_back(kind + identityOf(function));
              describe(out, attribute->getPriority());
            }
          };
          recordHook("constructor ", function.getAttr<ConstructorAttr>());
          recordHook("destructor ", function.getAttr<DestructorAttr>());
        }

        // Only one analysis might need the body of an instantiation or include a file that declares the function again.
        if (body != nullptr || source == Source::MainFile)
        {
          add(function, source, text);
        }
      }

      bool hasLifetimeEffects(VarDecl const& object) const
      {
        if (!object.isFileVarDecl() || object.isTemplated())
        {
          return false;
        }

        auto const* initializer = object.getInit();
        return object.needsDestruction(_context) != QualType::DK_none ||
               (initializer != nullptr && !object.hasConstantInitialization() && initializer->HasSideEffects(_context));
      }

      void addVariable(DeclaratorDecl const& variable, Expr const* initializer, Source source)
      {
        auto text = std::string{};
        auto out = llvm::raw_string_ostream{text};
        describe(out, initializer);

        auto const* object = dyn_cast<VarDecl>(&variable);
        bool const isDefinition =
          object != nullptr && object->isThisDeclarationADefinition() != VarDecl::DeclarationOnly;

        if (source == Source::MainFile || object == nullptr || isDefinition)
        {
          add(variable, source, text);
        }

        if (isDefinition && hasLifetimeEffects(*object))
        {
          auto& effect = _result.lifetimeEffects.emplace_back(identityOf(*object));

          if (auto const* priority = object->getAttr<InitPriorityAttr>(); priority != nullptr)
          {
            effect += " init_priority " + std::to_string(priority->getPriority());
          }
        }
      }

      void addClass(CXXRecordDecl const& record, Source source)
      {
        if (!record.isThisDeclarationADefinition() || record.isInvalidDecl())
        {
          return;
        }

        auto text = std::string{};
        auto out = llvm::raw_string_ostream{text};

        if (!record.isDependentContext())
        {
          auto const& layout = _context.getASTRecordLayout(&record);
          out << layout.getSize().getQuantity() << ' ' << layout.getAlignment().getQuantity();

          for (std::uint32_t index = 0; index < layout.getFieldCount(); ++index)
          {
            out << ' ' << layout.getFieldOffset(index);
          }
        }

        for (auto const& base : record.bases())
        {
          out << ' ' << describeType(base.getType());
        }

        // Their types tell which class can have changed the layout.
        for (auto const* field : record.fields())
        {
          out << ' ' << describeType(field->getType());
        }

        add(record, source, text);
        describeMembers(record, source);
      }

      // Each declaration of the template lists all its specializations.
      void describeSpecializations(TemplateDecl const& declaration)
      {
        auto const describeEach = [&](auto const& specializations, auto const& describeOne)
        {
          // To describe one can add others.
          for (auto const* specialization : llvm::to_vector(specializations))
          {
            if ((isIncluded(declaration) || canLookIntoClass(*specialization) || canUseOtherFile(*specialization)) &&
                _specializations.insert(specialization).second)
            {
              addOrigin(*specialization);
              describeOne(*specialization);
            }
          }
        };

        if (auto const* functions = dyn_cast<FunctionTemplateDecl>(&declaration); functions != nullptr)
        {
          describeEach(functions->specializations(),
                       [&](FunctionDecl const& function) { addFunction(function, Source::Instantiation); });
        }
        else if (auto const* classes = dyn_cast<ClassTemplateDecl>(&declaration); classes != nullptr)
        {
          describeEach(
            classes->specializations(), [&](CXXRecordDecl const& record) { addClass(record, Source::Instantiation); });
        }
        else if (auto const* variables = dyn_cast<VarTemplateDecl>(&declaration); variables != nullptr)
        {
          describeEach(variables->specializations(),
                       [&](VarDecl const& variable)
                       { addVariable(variable, variable.getInit(), Source::Instantiation); });
        }
      }

      void describeMembers(DeclContext const& scope, Source source)
      {
        for (auto const* declaration : scope.decls())
        {
          if (auto const* pattern = dyn_cast<TemplateDecl>(declaration); pattern != nullptr)
          {
            describeSpecializations(*pattern);
          }

          if (declaration->isImplicit())
          {
            continue;
          }

          if (source == Source::Instantiation)
          {
            describeDeclaration(*declaration, source);
          }
          else if (isIncluded(*declaration))
          {
            _isLenient = !isInMainFile(*declaration);
            describeDeclaration(*declaration, _isLenient ? Source::OtherFile : Source::MainFile);
          }
          // A class of another file can contain templates.
          else if (isa<NamespaceDecl, LinkageSpecDecl, ExportDecl, CXXRecordDecl>(declaration) &&
                   !cast<DeclContext>(declaration)->isDependentContext())
          {
            describeMembers(*cast<DeclContext>(declaration), source);
          }
        }
      }

      void describeDeclaration(Decl const& declaration, Source source)
      {
        if (auto const* pattern = dyn_cast<TemplateDecl>(&declaration); pattern != nullptr)
        {
          // The code of a template can also have parts that do not depend on its parameters.
          if (auto const* templated = pattern->getTemplatedDecl();
              templated != nullptr && source != Source::Instantiation)
          {
            describeDeclaration(*templated, source);
          }
        }
        else if (auto const* record = dyn_cast<CXXRecordDecl>(&declaration); record != nullptr)
        {
          addClass(*record, source);
        }
        else if (auto const* function = dyn_cast<FunctionDecl>(&declaration); function != nullptr)
        {
          addFunction(*function, source);
        }
        else if (auto const* variable = dyn_cast<VarDecl>(&declaration); variable != nullptr)
        {
          addVariable(*variable, variable->getInit(), source);
        }
        else if (auto const* field = dyn_cast<FieldDecl>(&declaration); field != nullptr)
        {
          auto const* initializer = field->hasInClassInitializer() ? field->getInClassInitializer() : nullptr;

          // Clang instantiates it only for a constructor that needs it.
          if (initializer != nullptr || !field->hasInClassInitializer())
          {
            addVariable(*field, initializer, source);
          }
        }
        else if (auto const* alias = dyn_cast<TypedefNameDecl>(&declaration); alias != nullptr)
        {
          add(*alias, source, describeType(alias->getUnderlyingType()));
        }
        else if (auto const* enumerator = dyn_cast<EnumConstantDecl>(&declaration); enumerator != nullptr)
        {
          add(*enumerator, source, toString(enumerator->getInitVal(), kDecimal));
        }
        else if (auto const* scope = dyn_cast<DeclContext>(&declaration); scope != nullptr)
        {
          describeMembers(*scope, source);
        }
      }

      Sema& _sema;
      ASTContext& _context;
      SourceManager const& _sources;
      PrintingPolicy _policy;
      ArrayRef<std::string> _classNames;
      Extent _extent;
      // In other files, only the instantiations tell what dependent code does.
      bool _isLenient = false;
      llvm::DenseSet<Decl const*> _specializations;
      llvm::DenseMap<void const*, std::uint32_t> _lengths;
      llvm::DenseMap<void const*, bool> _foreignTypes;
      llvm::DenseMap<void const*, std::string> _names;
      llvm::DenseMap<NamedDecl const*, std::string> _identities;
      Snapshot _result;
    };
  } // namespace

  Snapshot takeSnapshot(Sema& sema, ArrayRef<std::string> classNames, Extent extent)
  {
    return Describer{sema, classNames, extent}.take();
  }

  bool hasSameMeaning(Snapshot const& before, Snapshot const& after)
  {
    if (!before.isComplete || !after.isComplete || before.lifetimeEffects != after.lifetimeEffects ||
        before.declarations != after.declarations)
    {
      return false;
    }

    // Only one version may need an instantiation or include the file that declares it.
    return llvm::all_of(after.others,
                        [&](auto const& entry)
                        {
                          auto const other = before.others.find(entry.getKey());
                          return other == before.others.end() || llvm::includes(other->getValue(), entry.getValue());
                        });
  }
} // namespace clang::tidy::aobus
