// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseStdToArrayCheck.h"

#include "InitializationHelpers.h"
#include "support/ValueTypes.h"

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
      return record == nullptr || (isFlatValueAggregate(*record) && record->hasSimpleMoveConstructor());
    }

    // Whether the list writes each element of the array. In std::array<T, 1>{1}, the braces of T{1} can be missing,
    // but to_array needs them.
    bool containsWrittenElements(InitListExpr const& list, InitListExpr const& elements)
    {
      auto const* syntax = list.getSyntacticForm() != nullptr ? list.getSyntacticForm() : &list;
      return list.isExplicit() && syntax->getNumInits() == elements.getNumInits() &&
             llvm::all_of(llvm::zip(syntax->inits(), elements.inits()),
                          [](auto const& pair)
                          {
                            auto const& [written, element] = pair;
                            auto const* fields = dyn_cast<InitListExpr>(element);
                            return fields == nullptr || fields->isExplicit() || isa<InitListExpr>(written);
                          });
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

    // A dependent extent can match the initializer count in just one specialization.
    finder->addMatcher(varDecl(unless(isExpansionInSystemHeader()),
                               unless(isImplicit()),
                               unless(parmVarDecl()),
                               hasType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(
                                 classTemplateSpecializationDecl(hasName("::std::array")).bind("specDecl"))))),
                               hasInitializer(expr().bind("initExpr")),
                               unless(isInstantiated()))
                         .bind("varDecl"),
                       this);
  }

  void UseStdToArrayCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* variable = result.Nodes.getNodeAs<VarDecl>("varDecl");
    auto const loc = variable->getBeginLoc();
    auto const* typeInfo = variable->getTypeSourceInfo();

    // Each redeclaration shares the initializer, but only one of them wrote it.
    if (loc.isInvalid() || loc.isMacroID() || result.SourceManager->isInSystemHeader(loc) || typeInfo == nullptr ||
        !variable->hasInit())
    {
      return;
    }

    auto const* init = result.Nodes.getNodeAs<Expr>("initExpr")->IgnoreImplicit();

    if (auto const* cast = dyn_cast<CXXFunctionalCastExpr>(init); cast != nullptr)
    {
      typeInfo = cast->getTypeInfoAsWritten();
      init = cast->getSubExpr()->IgnoreImplicit();
    }

    // Count the backing array's elements, not the fields of a brace-elided aggregate.
    auto const* list = dyn_cast<InitListExpr>(init);

    if (list == nullptr || list->getNumInits() != 1)
    {
      return;
    }

    auto const* elements = dyn_cast<InitListExpr>(list->getInit(0));
    auto const& args = result.Nodes.getNodeAs<ClassTemplateSpecializationDecl>("specDecl")->getTemplateArgs();

    // to_array deduces a nonzero extent from the written elements, losing any implicit tail.
    if (elements == nullptr || !elements->getType()->isArrayType() || elements->hasArrayFiller() ||
        elements->getNumInits() == 0 || args.size() != 2 || args[0].getKind() != TemplateArgument::Type ||
        args[1].getKind() != TemplateArgument::Integral ||
        args[1].getAsIntegral().getLimitedValue() != elements->getNumInits())
    {
      return;
    }

    // A flattened sequence of fields cannot deduce the bound of T[N] in to_array<T>.
    if (!containsWrittenElements(*list, *elements) && !containsWrittenElements(*elements, *elements))
    {
      return;
    }

    if (!hasExplicitTemplateArgs(typeInfo->getTypeLoc().getUnqualifiedLoc()) &&
        !llvm::any_of(elements->inits(), hasWrittenElementType))
    {
      return;
    }

    // to_array creates the elements before the variable.
    if (!canTransferElement(args[0].getAsType()) || containsReferenceTo(*variable, *init) || containsOwnName(*variable))
    {
      return;
    }

    diag(loc, "use std::to_array<T>({...}) instead of std::array for array creation");
  }
} // namespace clang::tidy::aobus
