// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#include "ExplicitPathConversionCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/StringExtras.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  namespace
  {
    bool hasCharTemplateArgument(QualType type, ASTContext const& context)
    {
      auto const* record = type.getCanonicalType()->getAsCXXRecordDecl();
      auto const* specialization = dyn_cast_or_null<ClassTemplateSpecializationDecl>(record);

      if (specialization == nullptr)
      {
        return false;
      }

      auto const& arguments = specialization->getTemplateArgs();
      return arguments.size() > 0 && arguments[0].getKind() == TemplateArgument::Type &&
             ASTContext::hasSameType(arguments[0].getAsType(), context.CharTy);
    }

    bool isNarrowText(QualType type, ASTContext const& context)
    {
      type = type.getNonReferenceType().getCanonicalType().getUnqualifiedType();

      if (auto const* pointer = type->getAs<PointerType>(); pointer != nullptr)
      {
        return ASTContext::hasSameType(pointer->getPointeeType().getUnqualifiedType(), context.CharTy);
      }

      if (auto const* array = context.getAsArrayType(type); array != nullptr)
      {
        return ASTContext::hasSameType(array->getElementType().getUnqualifiedType(), context.CharTy);
      }

      return hasCharTemplateArgument(type, context);
    }

    bool isAsciiLiteral(Expr const* source)
    {
      while (true)
      {
        source = source->IgnoreParenImpCasts();

        if (auto const* temporary = dyn_cast<MaterializeTemporaryExpr>(source); temporary != nullptr)
        {
          source = temporary->getSubExpr();
        }
        else if (auto const* construction = dyn_cast<CXXConstructExpr>(source);
                 construction != nullptr && construction->getNumArgs() == 1)
        {
          source = construction->getArg(0);
        }
        else
        {
          break;
        }
      }

      auto const* literal = dyn_cast<StringLiteral>(source);
      return literal != nullptr && llvm::isASCII(literal->getBytes());
    }
  } // namespace

  ExplicitPathConversionCheck::ExplicitPathConversionCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _sourceScope{*this, Options}
    , _constructionAdvice{Options.get("ConstructionAdvice", "make the source encoding explicit").str()}
    , _conversionAdvice{
        Options
          .get("ConversionAdvice", "use u8string() or generic_u8string() for UTF-8 text, or native() for native paths")
          .str(),
      }
  {
  }

  void ExplicitPathConversionCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    _sourceScope.storeOptions(Options, options);
    Options.store(options, "ConstructionAdvice", _constructionAdvice);
    Options.store(options, "ConversionAdvice", _conversionAdvice);
  }

  void ExplicitPathConversionCheck::registerMatchers(MatchFinder* finder)
  {
    auto const path = cxxRecordDecl(hasName("::std::filesystem::path"));
    finder->addMatcher(cxxMemberCallExpr(callee(cxxMethodDecl(hasAnyName("string", "generic_string"), ofClass(path))))
                         .bind("pathStringCall"),
                       this);
    finder->addMatcher(
      cxxConstructExpr(hasDeclaration(cxxConstructorDecl(ofClass(path)))).bind("pathConstruction"), this);
  }

  void ExplicitPathConversionCheck::check(MatchFinder::MatchResult const& result)
  {
    if (auto const* construction = result.Nodes.getNodeAs<CXXConstructExpr>("pathConstruction");
        construction != nullptr)
    {
      if (construction->getNumArgs() >= 1 && isNarrowText(construction->getArg(0)->getType(), *result.Context) &&
          !isAsciiLiteral(construction->getArg(0)) &&
          _sourceScope.shouldCheck(*result.SourceManager, construction->getBeginLoc()))
      {
        diag(construction->getBeginLoc(),
             "std::filesystem::path construction from narrow text has an ambient encoding; %0")
          << _constructionAdvice;
      }

      return;
    }

    auto const* call = result.Nodes.getNodeAs<CXXMemberCallExpr>("pathStringCall");

    if (call != nullptr && hasCharTemplateArgument(call->getType(), *result.Context) &&
        _sourceScope.shouldCheck(*result.SourceManager, call->getBeginLoc()))
    {
      diag(call->getBeginLoc(), "std::filesystem::path narrow string conversion has an ambient encoding; %0")
        << _conversionAdvice;
    }
  }
} // namespace clang::tidy::aobus
