// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseSizedIntegerTypesCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclObjC.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprObjC.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Casting.h>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  UseSizedIntegerTypesCheck::UseSizedIntegerTypesCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
  {
  }

  void UseSizedIntegerTypesCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    auto const builtinLoc = typeLoc(loc(builtinType()), unless(isExpansionInSystemHeader())).bind("tl");

    finder->addMatcher(varDecl(hasTypeLoc(builtinLoc)).bind("decl"), this);
    finder->addMatcher(fieldDecl(hasTypeLoc(builtinLoc)).bind("decl"), this);
    finder->addMatcher(functionDecl(hasReturnTypeLoc(builtinLoc)).bind("decl"), this);
    finder->addMatcher(explicitCastExpr(hasTypeLoc(builtinLoc)), this);
  }

  namespace
  {
    bool hasFixedInterface(ValueDecl const* decl)
    {
      auto const* function = llvm::dyn_cast<FunctionDecl>(decl);

      if (auto const* parameter = llvm::dyn_cast<ParmVarDecl>(decl); parameter != nullptr)
      {
        auto const* context = parameter->getDeclContext();

        if (llvm::isa<ObjCMethodDecl>(context))
        {
          return true;
        }

        function = llvm::dyn_cast<FunctionDecl>(context);
      }

      if (function != nullptr)
      {
        auto const* method = llvm::dyn_cast<CXXMethodDecl>(function);
        return function->isMain() || function->isExternC() ||
               (method != nullptr && method->size_overridden_methods() > 0);
      }

      auto const* variable = llvm::dyn_cast<VarDecl>(decl);
      return variable != nullptr && variable->isExternC();
    }

    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    struct ExternCUsageVisitor : public RecursiveASTVisitor<ExternCUsageVisitor>
    {
      llvm::SmallPtrSetImpl<ValueDecl const*>& arguments;

      explicit ExternCUsageVisitor(llvm::SmallPtrSetImpl<ValueDecl const*>& args)
        : arguments{args}
      {
      }

      bool VisitCallExpr(CallExpr* call)
      {
        if (auto const* calleeDecl = call->getDirectCallee(); calleeDecl != nullptr && calleeDecl->isExternC())
        {
          for (auto const* argument : call->arguments())
          {
            if (auto const* decl = referencedDecl(argument); decl != nullptr)
            {
              arguments.insert(decl);
            }
          }
        }

        return true;
      }

      static ValueDecl const* referencedDecl(Expr const* expr)
      {
        if (expr == nullptr)
        {
          return nullptr;
        }

        expr = expr->IgnoreParenCasts();

        if (auto const* declRef = llvm::dyn_cast<DeclRefExpr>(expr); declRef != nullptr)
        {
          return declRef->getDecl();
        }

        if (auto const* memberExpr = llvm::dyn_cast<MemberExpr>(expr); memberExpr != nullptr)
        {
          return memberExpr->getMemberDecl();
        }

        if (auto const* ivarRef = llvm::dyn_cast<ObjCIvarRefExpr>(expr); ivarRef != nullptr)
        {
          return ivarRef->getDecl();
        }

        if (auto const* unOp = llvm::dyn_cast<UnaryOperator>(expr); unOp != nullptr)
        {
          return referencedDecl(unOp->getSubExpr());
        }

        return nullptr;
      }
    };

    bool isIvarPassedToExternC(ObjCIvarDecl const* ivar)
    {
      // Subclasses can use exposed ivars; other translation units' categories
      // can use even private ivars declared in a header.
      if (auto const& sm = ivar->getASTContext().getSourceManager();
          ivar->getCanonicalAccessControl() != ObjCIvarDecl::Private ||
          !sm.isWrittenInMainFile(sm.getSpellingLoc(ivar->getLocation())))
      {
        return true;
      }

      auto const* classInterface = ivar->getContainingInterface();
      auto* implementation = classInterface != nullptr ? classInterface->getImplementation() : nullptr;

      // A header alone cannot establish how native methods use the ivar.
      if (implementation == nullptr)
      {
        return true;
      }

      auto arguments = llvm::SmallPtrSet<ValueDecl const*, 4>{};
      auto visitor = ExternCUsageVisitor{arguments};
      visitor.TraverseDecl(implementation);

      if (arguments.contains(ivar))
      {
        return true;
      }

      for (auto const* category : classInterface->known_categories())
      {
        if (auto* categoryImplementation = category->getImplementation(); categoryImplementation != nullptr)
        {
          visitor.TraverseDecl(categoryImplementation);

          if (arguments.contains(ivar))
          {
            return true;
          }
        }
      }

      return false;
    }
  } // namespace

  bool UseSizedIntegerTypesCheck::isPassedToExternC(ValueDecl const* decl)
  {
    // The same method body can be queried for parameters, locals and several fields.
    auto const usedIn = [this, decl](Stmt* body)
    {
      if (body == nullptr)
      {
        return false;
      }

      auto [it, inserted] = _externCArguments.try_emplace(body);

      if (inserted)
      {
        auto visitor = ExternCUsageVisitor{it->second};
        visitor.TraverseStmt(body);
      }

      return it->second.contains(decl);
    };

    if (auto const* var = llvm::dyn_cast<VarDecl>(decl); var != nullptr)
    {
      auto const* context = var->getDeclContext();
      return context != nullptr && llvm::isa<FunctionDecl, ObjCMethodDecl, BlockDecl>(context) &&
             usedIn(llvm::cast<Decl>(context)->getBody());
    }

    if (auto const* ivar = llvm::dyn_cast<ObjCIvarDecl>(decl); ivar != nullptr)
    {
      return isIvarPassedToExternC(ivar);
    }

    if (auto const* field = llvm::dyn_cast<FieldDecl>(decl); field != nullptr)
    {
      for (auto const* member : field->getParent()->decls())
      {
        if (auto const* method = llvm::dyn_cast<FunctionDecl>(member);
            method != nullptr && method->hasBody() && usedIn(method->getBody()))
        {
          return true;
        }
      }
    }

    return false;
  }

  void UseSizedIntegerTypesCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const builtinLoc = result.Nodes.getNodeAs<TypeLoc>("tl")->getAs<BuiltinTypeLoc>();

    if (builtinLoc.isNull())
    {
      return;
    }

    auto const loc = builtinLoc.getBeginLoc();

    if (loc.isInvalid() || loc.isMacroID())
    {
      return;
    }

    auto const* decl = result.Nodes.getNodeAs<ValueDecl>("decl");
    auto const* type = builtinLoc.getTypePtr();
    auto const kind = type->getKind();
    auto replacement = StringRef{};
    bool isLong = false;

    switch (kind)
    {
      case BuiltinType::Short: replacement = "std::int16_t"; break;
      case BuiltinType::UShort: replacement = "std::uint16_t"; break;
      case BuiltinType::Int: replacement = "std::int32_t"; break;
      case BuiltinType::UInt: replacement = "std::uint32_t"; break;
      case BuiltinType::Long:
        isLong = true;
        replacement = "std::ptrdiff_t";
        break;
      case BuiltinType::ULong:
        isLong = true;
        replacement = "std::size_t";
        break;
      case BuiltinType::LongLong: replacement = "std::int64_t"; break;
      case BuiltinType::ULongLong: replacement = "std::uint64_t"; break;
      default: return;
    }

    if (decl != nullptr && (hasFixedInterface(decl) || isPassedToExternC(decl)))
    {
      return;
    }

    if (isLong && decl != nullptr)
    {
      diag(loc, "prefer explicit sized integer types over '%0' (review external C API compatibility)")
        << type->getName(result.Context->getPrintingPolicy());
      return;
    }

    diag(loc, "prefer explicit sized integer type '%0' over '%1'")
      << replacement << type->getName(result.Context->getPrintingPolicy());
  }
} // namespace clang::tidy::aobus
