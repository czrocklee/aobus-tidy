// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ResultNamingConventionCheck.h"

#include "FunctionNamingHelpers.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>

#include <algorithm>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    UnresolvedLookupExpr const* unresolvedCallee(Expr const& init)
    {
      auto const* call = dyn_cast<CallExpr>(init.IgnoreImplicitAsWritten());
      return call != nullptr ? dyn_cast<UnresolvedLookupExpr>(call->getCallee()->IgnoreParenImpCasts()) : nullptr;
    }
  } // namespace

  ResultNamingConventionCheck::ResultNamingConventionCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _resultTypes{utils::options::parseStringList(Options.get("ResultTypes", "std::expected"))}
    , _shortName{Options.get("ShortName", "res")}
    , _suffix{Options.get("Suffix", "Res")}
    , _memberPrefix{Options.get("MemberPrefix", "_")}
  {
  }

  void ResultNamingConventionCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "ResultTypes", utils::options::serializeStringList(_resultTypes));
    Options.store(options, "ShortName", _shortName);
    Options.store(options, "Suffix", _suffix);
    Options.store(options, "MemberPrefix", _memberPrefix);
  }

  StringRef ResultNamingConventionCheck::resultType(QualType type) const
  {
    return type.isNull() ? StringRef{} : function_naming::matchedTypeName(type.getNonReferenceType(), _resultTypes);
  }

  bool ResultNamingConventionCheck::hasResultInitializerContract(Expr const& source, Expr const& instantiated) const
  {
    auto const* lookup = unresolvedCallee(source);
    auto const* instantiatedCall = dyn_cast<CallExpr>(instantiated.IgnoreImplicitAsWritten());
    auto const* resolved = instantiatedCall != nullptr ? instantiatedCall->getDirectCallee() : nullptr;

    if (lookup == nullptr || resolved == nullptr)
    {
      return false;
    }

    FunctionDecl const& callee = function_naming::sourceFunctionDeclaration(*resolved);

    if (resultType(callee.getReturnType()).empty())
    {
      return false;
    }

    // Resolve only a function named by the source lookup. An arbitrary callable
    // parameter gaining a Result-returning operator() at instantiation is not proof.
    return std::ranges::any_of(lookup->decls(),
                               [&callee](NamedDecl const* declaration)
                               {
                                 auto const* function = declaration->getUnderlyingDecl()->getAsFunction();
                                 return function != nullptr &&
                                        &function_naming::sourceFunctionDeclaration(*function) == &callee;
                               });
  }

  void ResultNamingConventionCheck::registerMatchers(MatchFinder* finder)
  {
    if (_resultTypes.empty() || _shortName.empty() || _suffix.empty())
    {
      return;
    }

    finder->addMatcher(declaratorDecl(unless(functionDecl())).bind("result_decl"), this);
  }

  void ResultNamingConventionCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const* resultDecl = result.Nodes.getNodeAs<DeclaratorDecl>("result_decl");

    if (resultDecl == nullptr || resultDecl->getIdentifier() == nullptr || resultDecl->getLocation().isMacroID() ||
        sm.isInSystemHeader(resultDecl->getLocation()))
    {
      return;
    }

    if (StringRef const name = resultDecl->getName();
        name.empty() || name == "_" || name == _shortName ||
        (name.starts_with(_memberPrefix) && name.drop_front(_memberPrefix.size()) == _shortName) ||
        (name.ends_with(_suffix) && name != _suffix))
    {
      return;
    }

    auto const* variable = dyn_cast<VarDecl>(resultDecl);
    bool const initializedAuto = variable != nullptr && !isa<ParmVarDecl>(variable) && variable->hasInit() &&
                                 variable->getTypeSourceInfo() != nullptr &&
                                 variable->getTypeSourceInfo()->getType()->getContainedAutoType() != nullptr;
    auto const declaredType = resultType(resultDecl->getType());
    auto typeName = declaredType;

    if (typeName.empty() && initializedAuto)
    {
      typeName = resultType(variable->getInit()->getType());
    }

    // Only an unresolved named call can still prove a contract at instantiation.
    // Avoid building Clang's TU-wide parent map for unrelated declarations.
    if (typeName.empty() && (!initializedAuto || unresolvedCallee(*variable->getInit()) == nullptr))
    {
      return;
    }

    static auto const kInstantiated =
      declaratorDecl(hasAncestor(decl(anyOf(functionDecl(clang::ast_matchers::isTemplateInstantiation()),
                                            cxxRecordDecl(clang::ast_matchers::isTemplateInstantiation())))));

    // Join the two sets at the end of the translation unit so the source pattern
    // and its instantiations can arrive in either order.
    if (!match(kInstantiated, *resultDecl, *result.Context).empty())
    {
      if (initializedAuto && !declaredType.empty())
      {
        _instantiatedAutoVariables.push_back(variable);
      }

      return;
    }

    if (typeName.empty())
    {
      _sourceAutoVariables.try_emplace(variable->getLocation().getRawEncoding(), variable);
    }
    else
    {
      diagnoseDeclaration(*resultDecl, typeName);
    }
  }

  void ResultNamingConventionCheck::onEndOfTranslationUnit()
  {
    for (VarDecl const* variable : _instantiatedAutoVariables)
    {
      auto const* source = _sourceAutoVariables.lookup(variable->getLocation().getRawEncoding());

      if (source != nullptr && hasResultInitializerContract(*source->getInit(), *variable->getInit()))
      {
        diagnoseDeclaration(*source, resultType(variable->getType()));
      }
    }
  }

  void ResultNamingConventionCheck::diagnoseDeclaration(DeclaratorDecl const& declaration, StringRef typeName)
  {
    StringRef const name = declaration.getName();

    // Instantiated locals retain their source location, including generic lambda
    // bodies instantiated through more than one enclosing function specialization.
    if (!_diagnosedLocations.insert(declaration.getLocation().getRawEncoding()).second)
    {
      return;
    }

    if (isa<FieldDecl>(declaration) && !_memberPrefix.empty())
    {
      diag(declaration.getLocation(),
           "%0 field '%1' must be named '%2'/'%3%2' or end with '%4' (for example, 'open%4' or '%3open%4')")
        << typeName << name << _shortName << _memberPrefix << _suffix;
      return;
    }

    auto const* variableKind = isa<ParmVarDecl>(declaration) ? "parameter" : "variable";
    auto const* kind = isa<FieldDecl>(declaration) ? "field" : variableKind;
    diag(declaration.getLocation(), "%0 %1 '%2' must be named '%3' or end with '%4'")
      << typeName << kind << name << _shortName << _suffix;
  }
} // namespace clang::tidy::aobus
