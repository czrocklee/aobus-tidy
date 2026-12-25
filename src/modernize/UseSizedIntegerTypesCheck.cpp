// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseSizedIntegerTypesCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Attr.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclObjC.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/ExprObjC.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Type.h>
#include <clang/AST/TypeLoc.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/OperatorKinds.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/TargetInfo.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/Support/Casting.h>

#include <cstdint>
#include <string>

using clang::ast_matchers::isInstantiated;
using clang::ast_matchers::match;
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

    finder->addMatcher(
      declaratorDecl(anyOf(varDecl(), fieldDecl(), functionDecl()), unless(isExpansionInSystemHeader())).bind("decl"),
      this);
    finder->addMatcher(explicitCastExpr(unless(isExpansionInSystemHeader())).bind("cast"), this);
  }

  namespace
  {
    bool isFixedOperatorParameter(FunctionDecl const& function, ParmVarDecl const& parameter)
    {
      auto const op = function.getOverloadedOperator();
      return function.getLiteralIdentifier() != nullptr ||
             ((op == OO_PlusPlus || op == OO_MinusMinus) &&
              parameter.getType()->isSpecificBuiltinType(BuiltinType::Int));
    }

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

        if (function != nullptr && isFixedOperatorParameter(*function, *parameter))
        {
          return true;
        }
      }

      if (function != nullptr)
      {
        auto const* method = llvm::dyn_cast<CXXMethodDecl>(function);
        // The overridden function is unknown while a base class depends on a template argument.
        return function->isMain() || function->isExternC() ||
               (method != nullptr && (method->size_overridden_methods() > 0 || method->hasAttr<OverrideAttr>()));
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
        if (isExternCCall(*call))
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

      // The pointer or reference that a C function returns also fixes the type.
      bool VisitVarDecl(VarDecl* variable)
      {
        recordResult(variable, variable->getInit());
        return true;
      }

      bool VisitFieldDecl(FieldDecl* field)
      {
        recordResult(field, field->getInClassInitializer());
        return true;
      }

      bool VisitCXXConstructorDecl(CXXConstructorDecl* constructor)
      {
        for (auto const* initializer : constructor->inits())
        {
          recordResult(initializer->getAnyMember(), initializer->getInit());
        }

        return true;
      }

      bool VisitBinaryOperator(BinaryOperator* binary)
      {
        if (binary->getOpcode() == BO_Assign)
        {
          recordResult(referencedDecl(binary->getLHS()), binary->getRHS());
        }

        return true;
      }

      void recordResult(ValueDecl const* target, Expr const* value)
      {
        if (target == nullptr || value == nullptr ||
            !(target->getType()->isPointerType() || target->getType()->isReferenceType()))
        {
          return;
        }

        value = value->IgnoreParenImpCasts();

        if (auto const* list = llvm::dyn_cast<InitListExpr>(value); list != nullptr && list->getNumInits() == 1)
        {
          value = list->getInit(0)->IgnoreParenImpCasts();
        }

        if (auto const* call = llvm::dyn_cast<CallExpr>(value); call != nullptr && isExternCCall(*call))
        {
          arguments.insert(llvm::isa<ParmVarDecl>(target) ? target : llvm::cast<ValueDecl>(target->getCanonicalDecl()));
        }
      }

      static bool isExternCCall(CallExpr const& call)
      {
        if (auto const* callee = call.getDirectCallee(); callee != nullptr)
        {
          return callee->isExternC();
        }

        // An argument that depends on a template parameter leaves the call unresolved.
        auto const* overloads = llvm::dyn_cast<OverloadExpr>(call.getCallee()->IgnoreParenImpCasts());
        return overloads != nullptr && llvm::any_of(overloads->decls(),
                                                    [](NamedDecl const* declaration)
                                                    {
                                                      auto const* function =
                                                        declaration->getUnderlyingDecl()->getAsFunction();
                                                      return function != nullptr && function->isExternC();
                                                    });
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
          // A parameter belongs to one declaration, but a variable can have several.
          auto const* decl = declRef->getDecl();
          return llvm::isa<ParmVarDecl>(decl) ? decl : llvm::cast<ValueDecl>(decl->getCanonicalDecl());
        }

        if (auto const* memberExpr = llvm::dyn_cast<MemberExpr>(expr); memberExpr != nullptr)
        {
          return llvm::cast<ValueDecl>(memberExpr->getMemberDecl()->getCanonicalDecl());
        }

        if (auto const* ivarRef = llvm::dyn_cast<ObjCIvarRefExpr>(expr); ivarRef != nullptr)
        {
          return ivarRef->getDecl();
        }

        if (auto const* unOp = llvm::dyn_cast<UnaryOperator>(expr); unOp != nullptr)
        {
          return referencedDecl(unOp->getSubExpr());
        }

        if (auto const* subscript = llvm::dyn_cast<ArraySubscriptExpr>(expr); subscript != nullptr)
        {
          return referencedDecl(subscript->getBase());
        }

        if (auto const* binary = llvm::dyn_cast<BinaryOperator>(expr);
            binary != nullptr && binary->isAdditiveOp() && binary->getType()->isPointerType())
        {
          auto const* left = binary->getLHS();
          return referencedDecl(left->IgnoreParenImpCasts()->getType()->isIntegerType() ? binary->getRHS() : left);
        }

        return nullptr;
      }
    };

    // Whether code that this translation unit does not contain can pass the ivar to a C function.
    bool hasUnknownUses(ObjCIvarDecl const& ivar)
    {
      // Subclasses can use exposed ivars; other translation units' categories
      // can use even private ivars declared in a header.
      auto const& sm = ivar.getASTContext().getSourceManager();
      auto const* classInterface = ivar.getContainingInterface();
      return ivar.getCanonicalAccessControl() != ObjCIvarDecl::Private ||
             !sm.isWrittenInMainFile(sm.getSpellingLoc(ivar.getLocation())) || classInterface == nullptr ||
             classInterface->getImplementation() == nullptr;
    }

    // Finds the integer in declarations such as `int const&` and `int* values[2]`.
    BuiltinTypeLoc integerLoc(TypeLoc loc)
    {
      while (true)
      {
        loc = loc.getUnqualifiedLoc();

        if (auto const pointer = loc.getAs<PointerTypeLoc>(); !pointer.isNull())
        {
          loc = pointer.getPointeeLoc();
        }
        else if (auto const reference = loc.getAs<ReferenceTypeLoc>(); !reference.isNull())
        {
          loc = reference.getPointeeLoc();
        }
        else if (auto const member = loc.getAs<MemberPointerTypeLoc>(); !member.isNull())
        {
          loc = member.getPointeeLoc();
        }
        else if (auto const array = loc.getAs<ArrayTypeLoc>(); !array.isNull())
        {
          loc = array.getElementLoc();
        }
        else if (auto const paren = loc.getAs<ParenTypeLoc>(); !paren.isNull())
        {
          loc = paren.getInnerLoc();
        }
        else
        {
          return loc.getAs<BuiltinTypeLoc>();
        }
      }
    }

    TypeLoc writtenType(DeclaratorDecl const* decl, ExplicitCastExpr const* cast)
    {
      if (auto const* function = llvm::dyn_cast_or_null<FunctionDecl>(decl); function != nullptr)
      {
        auto const functionLoc = function->getFunctionTypeLoc();
        return functionLoc.isNull() ? TypeLoc{} : functionLoc.getReturnLoc();
      }

      auto const* info = decl != nullptr ? decl->getTypeSourceInfo() : cast->getTypeInfoAsWritten();
      return info != nullptr ? info->getTypeLoc() : TypeLoc{};
    }

    // The declarators in `long left, right;` share one type specifier.
    SourceLocation integerLocation(DeclaratorDecl const& decl)
    {
      auto const typeLoc = writtenType(&decl, nullptr);
      auto const builtin = typeLoc.isNull() ? BuiltinTypeLoc{} : integerLoc(typeLoc);
      return builtin.isNull() ? SourceLocation{} : builtin.getBeginLoc();
    }

    struct FixedWidthType final
    {
      std::string name;
      bool isSameType = false;
    };

    // std::int64_t is long on some targets and long long on others.
    FixedWidthType fixedWidthType(BuiltinType const& type, ASTContext const& context)
    {
      auto const& target = context.getTargetInfo();
      bool const isSigned = type.isSignedInteger();
      auto const width = static_cast<std::uint32_t>(context.getTypeSize(&type));
      auto fixedType = target.getIntTypeByWidth(width, true);

      if (width == target.getShortWidth())
      {
        fixedType = target.getInt16Type();
      }
      else if (width == target.getLongLongWidth())
      {
        fixedType = target.getInt64Type();
      }

      auto kind = BuiltinType::Void;

      switch (fixedType)
      {
        case TargetInfo::SignedShort: kind = isSigned ? BuiltinType::Short : BuiltinType::UShort; break;
        case TargetInfo::SignedInt: kind = isSigned ? BuiltinType::Int : BuiltinType::UInt; break;
        case TargetInfo::SignedLong: kind = isSigned ? BuiltinType::Long : BuiltinType::ULong; break;
        case TargetInfo::SignedLongLong: kind = isSigned ? BuiltinType::LongLong : BuiltinType::ULongLong; break;
        default: break;
      }

      return {
        .name = (isSigned ? "std::int" : "std::uint") + std::to_string(width) + "_t",
        .isSameType = kind == type.getKind(),
      };
    }
  } // namespace

  bool UseSizedIntegerTypesCheck::isPassedToExternC(ValueDecl const& decl)
  {
    if (auto const* ivar = llvm::dyn_cast<ObjCIvarDecl>(&decl); ivar != nullptr && hasUnknownUses(*ivar))
    {
      return true;
    }

    if (!_hasExternCArguments)
    {
      auto& context = decl.getASTContext();
      auto visitor = ExternCUsageVisitor{_externCArguments};

      for (auto* declaration : context.getTranslationUnitDecl()->decls())
      {
        if (!context.getSourceManager().isInSystemHeader(declaration->getLocation()))
        {
          visitor.TraverseDecl(declaration);
        }
      }

      for (auto const* argument : _externCArguments)
      {
        if (auto const* declarator = llvm::dyn_cast<DeclaratorDecl>(argument); declarator != nullptr)
        {
          _externCTypes.insert(integerLocation(*declarator));
        }
      }

      _hasExternCArguments = true;
    }

    auto const* argument = &decl;

    if (auto const* parameter = llvm::dyn_cast<ParmVarDecl>(&decl); parameter != nullptr)
    {
      // Redeclarations have distinct parameter nodes; the body references the definition's parameters.
      auto const* function = llvm::dyn_cast<FunctionDecl>(parameter->getDeclContext());
      auto const* definition = function != nullptr ? function->getDefinition() : nullptr;

      if (auto const index = parameter->getFunctionScopeIndex();
          definition != nullptr && parameter->getFunctionScopeDepth() == 0 && index < definition->getNumParams())
      {
        argument = definition->getParamDecl(index);
      }
    }
    else
    {
      argument = llvm::cast<ValueDecl>(decl.getCanonicalDecl());
    }

    auto const* declarator = llvm::dyn_cast<DeclaratorDecl>(&decl);
    auto const location = declarator != nullptr ? integerLocation(*declarator) : SourceLocation{};
    return _externCArguments.contains(argument) || (location.isValid() && _externCTypes.contains(location));
  }

  void UseSizedIntegerTypesCheck::onEndOfTranslationUnit()
  {
    _externCArguments.clear();
    _externCTypes.clear();
    _hasExternCArguments = false;
  }

  void UseSizedIntegerTypesCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* decl = result.Nodes.getNodeAs<DeclaratorDecl>("decl");
    auto const typeLoc = writtenType(decl, result.Nodes.getNodeAs<ExplicitCastExpr>("cast"));
    auto const builtinLoc = typeLoc.isNull() ? BuiltinTypeLoc{} : integerLoc(typeLoc);

    if (builtinLoc.isNull())
    {
      return;
    }

    auto const loc = builtinLoc.getBeginLoc();
    auto const* type = builtinLoc.getTypePtr();

    if (loc.isInvalid() || loc.isMacroID())
    {
      return;
    }

    auto replacement = FixedWidthType{};

    switch (type->getKind())
    {
      case BuiltinType::Short:
      case BuiltinType::UShort:
      case BuiltinType::Int:
      case BuiltinType::UInt:
      case BuiltinType::LongLong:
      case BuiltinType::ULongLong: replacement = fixedWidthType(*type, *result.Context); break;
      case BuiltinType::Long:
      case BuiltinType::ULong: break;
      default: return;
    }

    // The template itself shows how it uses its variables.
    if (decl != nullptr && (hasFixedInterface(decl) || isPassedToExternC(*decl) ||
                            !match(isInstantiated(), *decl, *result.Context).empty()))
    {
      return;
    }

    auto const name = type->getName(result.Context->getPrintingPolicy());

    if (replacement.name.empty())
    {
      bool const isSigned = type->isSignedInteger();

      if (decl != nullptr ||
          !ASTContext::hasSameType(
            isSigned ? result.Context->getPointerDiffType() : result.Context->getSizeType(), QualType{type, 0}))
      {
        diag(loc, "prefer explicit sized integer types over '%0' (review external C API compatibility)") << name;
        return;
      }

      replacement = {.name = isSigned ? "std::ptrdiff_t" : "std::size_t", .isSameType = true};
    }

    diag(loc, "prefer explicit sized integer type '%0' over '%1'%select{; they are different types on this target|}2")
      << replacement.name << name << replacement.isSameType;
  }
} // namespace clang::tidy::aobus
