// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/ASTTypeTraits.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Sema/EnterExpressionEvaluationContext.h>
#include <clang/Sema/Scope.h>
#include <clang/Sema/Sema.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringRef.h>

#include <optional>

namespace clang
{
  class ASTContext;
  class CompilerInstance;
  class DeclContext;
  class DeclarationName;
  class Expr;
  class LookupResult;
  class QualType;
  class SourceLocation;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Clang's semantic analysis of the translation unit. Null if the host does not run frontend plugins.
  Sema* semaFor(ASTContext const& context);

  /// The compiler that analyzes the translation unit, under the same condition.
  CompilerInstance* compilerFor(ASTContext const& context);

  /// Gives Sema a scope for the translation unit again. It has none after parsing, but still needs one to declare a
  /// builtin function, for example where code passes an object of a class to '...'.
  class FileScope final
  {
  public:
    explicit FileScope(Sema& sema);
    ~FileScope();

    FileScope(FileScope const&) = delete;
    FileScope& operator=(FileScope const&) = delete;
    FileScope(FileScope&&) = delete;
    FileScope& operator=(FileScope&&) = delete;

  private:
    Sema& _sema;
    Scope* _outer;
    Scope _scope;
  };

  /// Lets Clang analyze an expression as if it stood at the given place in the source. Errors only make the query fail.
  ///
  /// Analysis can instantiate templates, which adds to the AST. Wait until the matchers have finished, that is, for
  /// ClangTidyCheck::onEndOfTranslationUnit(). By then, lookup also finds declarations after that place.
  class SemaQuery final
  {
  public:
    SemaQuery(Sema& sema, DynTypedNode const& place);
    ~SemaQuery();
    SemaQuery(SemaQuery const&) = delete;
    SemaQuery& operator=(SemaQuery const&) = delete;
    SemaQuery(SemaQuery&&) = delete;
    SemaQuery& operator=(SemaQuery&&) = delete;

    bool hasFailed() const;

    /// The argument without the conversions that Clang added for its present use, to analyze it again. Null if it has
    /// no such form, because the present use selected one of several functions.
    Expr* writtenArgument(Expr const& argument);

    /// The same for several arguments. Nothing if one of them has no such form.
    std::optional<llvm::SmallVector<Expr*, 4>> writtenArguments(llvm::ArrayRef<Expr const*> arguments);

    /// The same for the elements between the braces of an initializer.
    std::optional<llvm::SmallVector<Expr*, 4>> writtenElements(Expr const& initializer);

    /// Any value of the type, for a query that depends only on types.
    Expr* valueOf(QualType type) const;

    /// Ordinary qualified lookup without diagnostics. A missing scope gives an empty result.
    LookupResult lookupQualified(DeclContext* scope, DeclarationName name, SourceLocation location) const;
    LookupResult lookupQualified(DeclContext* scope, llvm::StringRef identifier) const;

  private:
    Sema& _sema;
    FileScope _fileScope;
    bool _wereDiagnosticsSuppressed;
    Sema::ContextRAII _scope;
    EnterExpressionEvaluationContext _evaluation;
    Sema::SFINAETrap _trap;
    DiagnosticErrorTrap _errors;
  };
} // namespace clang::tidy::aobus
