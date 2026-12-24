// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseStdToArrayCheck.h"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Specifiers.h>
#include <llvm/ADT/STLExtras.h>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    // to_array strips top-level cv and constructs each result element from an
    // array element. Direct aggregate initialization needs neither operation.
    bool canTransferElement(QualType type)
    {
      if (type.isConstQualified() || type.isVolatileQualified() || type->isArrayType())
      {
        return false;
      }

      auto const* record = type->getAsCXXRecordDecl();

      if (record == nullptr)
      {
        return true;
      }

      auto const* definition = record->getDefinition();

      if (definition == nullptr)
      {
        return false;
      }

      bool const move = definition->hasMoveConstructor();

      if (move ? definition->hasSimpleMoveConstructor() : definition->hasSimpleCopyConstructor())
      {
        return true;
      }

      return llvm::any_of(definition->ctors(),
                          [move](CXXConstructorDecl const* ctor)
                          {
                            if (ctor->isDeleted() || ctor->getAccess() != AS_public)
                            {
                              return false;
                            }

                            return move ? ctor->isMoveConstructor()
                                        : ctor->isCopyConstructor() &&
                                            ctor->getParamDecl(0)->getType().getNonReferenceType().isConstQualified();
                          });
    }

    InitListExpr const* writtenInitializer(Expr const& expr)
    {
      auto const* clean = expr.IgnoreImplicit();

      if (auto const* list = dyn_cast<InitListExpr>(clean); list != nullptr)
      {
        auto const* syntax = list->getSyntacticForm();
        return syntax != nullptr ? syntax : list;
      }

      if (auto const* construct = dyn_cast<CXXConstructExpr>(clean); construct != nullptr)
      {
        for (auto const* argument : construct->arguments())
        {
          if (auto const* list = writtenInitializer(*argument); list != nullptr)
          {
            return list;
          }
        }
      }

      return nullptr;
    }

    bool hasExplicitTemplateArgs(TypeLoc const cleanTypeLoc)
    {
      auto const tsLoc = cleanTypeLoc.getAs<TemplateSpecializationTypeLoc>();

      return !tsLoc.isNull() && tsLoc.getLAngleLoc().isValid();
    }

    bool hasWrittenElementType(Expr const* init)
    {
      if (init == nullptr)
      {
        return false;
      }

      auto const* clean = init->IgnoreImplicit();
      TypeSourceInfo const* info = nullptr;

      if (auto const* temp = dyn_cast<CXXTemporaryObjectExpr>(clean); temp != nullptr)
      {
        info = temp->getTypeSourceInfo();
      }
      else if (auto const* cast = dyn_cast<CXXFunctionalCastExpr>(clean); cast != nullptr)
      {
        info = cast->getTypeInfoAsWritten();
      }

      return info != nullptr && info->getTypeLoc().getSourceRange().isValid();
    }
  } // namespace

  void UseStdToArrayCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(varDecl(unless(isExpansionInSystemHeader()),
                               unless(isImplicit()),
                               unless(parmVarDecl()),
                               hasType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(
                                 classTemplateSpecializationDecl(hasName("::std::array")).bind("specDecl"))))),
                               hasInitializer(expr().bind("initExpr")))
                         .bind("varDecl"),
                       this);
  }

  void UseStdToArrayCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* variable = result.Nodes.getNodeAs<VarDecl>("varDecl");
    auto const loc = variable->getBeginLoc();
    auto const* typeInfo = variable->getTypeSourceInfo();

    if (loc.isInvalid() || loc.isMacroID() || result.SourceManager->isInSystemHeader(loc) || typeInfo == nullptr)
    {
      return;
    }

    auto const* elements = writtenInitializer(*result.Nodes.getNodeAs<Expr>("initExpr"));

    if (elements == nullptr)
    {
      return;
    }

    if (elements->getNumInits() == 1)
    {
      if (auto const* inner = dyn_cast<InitListExpr>(elements->getInit(0)->IgnoreImplicit()); inner != nullptr)
      {
        elements = inner;
      }
    }

    auto const& args = result.Nodes.getNodeAs<ClassTemplateSpecializationDecl>("specDecl")->getTemplateArgs();

    // to_array deduces a nonzero extent from the written elements, losing any implicit tail.
    if (elements->getNumInits() == 0 || args.size() != 2 || args[0].getKind() != TemplateArgument::Type ||
        args[1].getKind() != TemplateArgument::Integral ||
        args[1].getAsIntegral().getLimitedValue() != elements->getNumInits())
    {
      return;
    }

    if (!hasExplicitTemplateArgs(typeInfo->getTypeLoc().getUnqualifiedLoc()) &&
        !llvm::any_of(elements->inits(), hasWrittenElementType))
    {
      return;
    }

    if (!canTransferElement(args[0].getAsType()))
    {
      return;
    }

    diag(loc, "use std::to_array instead of std::array for array creation");
  }
} // namespace clang::tidy::aobus
