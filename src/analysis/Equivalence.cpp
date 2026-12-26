// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "Equivalence.h"

#include "Declarations.h"
#include "QualifiedNames.h"
#include "ValueTypes.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/Basic/LLVM.h>
#include <llvm/ADT/STLExtras.h>

#include <optional>

namespace clang::tidy::aobus
{
  namespace
  {
    bool isForeignClass(CXXRecordDecl const& record)
    {
      return !isFromStd(record);
    }

    // Whether copying or moving an object of the class can run a constructor that the program defines.
    bool canCopyWithOwnConstructor(CXXRecordDecl const& record)
    {
      return isForeignClass(record) &&
             llvm::any_of(record.decls(),
                          [](Decl const* member)
                          {
                            auto const* function = member->getAsFunction();
                            auto const* constructor = dyn_cast_or_null<CXXConstructorDecl>(function);
                            // A template can be the better match.
                            return constructor != nullptr &&
                                   (isa<FunctionTemplateDecl>(member) ||
                                    (constructor->isCopyOrMoveConstructor() && constructor->isUserProvided()));
                          });
    }

    // Skips what leaves the value as it is, such as the braces in int{1}.
    Expr const& significantPart(Expr const& expression)
    {
      auto const* part = expression.IgnoreParens();

      while (true)
      {
        Expr const* inner = nullptr;

        if (auto const* cast = dyn_cast<CastExpr>(part); cast != nullptr)
        {
          // The operand of a conversion by constructor is the constructor call.
          bool const isPlain = cast->getCastKind() == CK_NoOp || cast->getCastKind() == CK_ConstructorConversion;
          inner = isPlain ? cast->getSubExpr() : nullptr;
        }
        else if (auto const* parameter = dyn_cast<SubstNonTypeTemplateParmExpr>(part); parameter != nullptr)
        {
          inner = parameter->getReplacement();
        }
        else if (auto const* full = dyn_cast<FullExpr>(part); full != nullptr)
        {
          inner = full->getSubExpr();
        }
        else if (auto const* temporary = dyn_cast<MaterializeTemporaryExpr>(part); temporary != nullptr)
        {
          inner = temporary->getSubExpr();
        }
        else if (auto const* bound = dyn_cast<CXXBindTemporaryExpr>(part); bound != nullptr)
        {
          inner = bound->getSubExpr();
        }
        else if (auto const* list = dyn_cast<InitListExpr>(part); list != nullptr && list->getNumInits() == 1)
        {
          bool const isPlain = !list->getType()->isRecordType() && !list->getType()->isArrayType();
          inner = isPlain || list->isTransparent() ? list->getInit(0) : nullptr;
        }

        if (inner == nullptr)
        {
          return *part;
        }

        part = inner->IgnoreParens();
      }
    }

    struct AggregateParts final
    {
      ArrayRef<Expr const*> initializers;
      // Initializes the elements of an array for which the source has no initializer.
      Expr const* filler = nullptr;
    };

    // The initializers of the members or elements of an aggregate.
    std::optional<AggregateParts> aggregateParts(Expr const& expression)
    {
      if (auto const* list = dyn_cast<InitListExpr>(&expression); list != nullptr)
      {
        return AggregateParts{.initializers = ArrayRef<Expr*>{list->inits()}, .filler = list->getArrayFiller()};
      }

      if (auto const* list = dyn_cast<CXXParenListInitExpr>(&expression); list != nullptr)
      {
        return AggregateParts{.initializers = list->getInitExprs(), .filler = list->getArrayFiller()};
      }

      return std::nullopt;
    }

    // Whether the expression initializes an object without any argument, as T() and T{} do.
    bool isEmptyInitialization(Expr const& expression)
    {
      if (auto const* construct = dyn_cast<CXXConstructExpr>(&expression); construct != nullptr)
      {
        return llvm::all_of(construct->arguments(), [](Expr const* argument) { return argument->isDefaultArgument(); });
      }

      auto const isEmpty = [](Expr const* part) { return isEmptyInitialization(significantPart(*part)); };

      auto const optParts = aggregateParts(expression);
      return isa<ImplicitValueInitExpr, CXXScalarValueInitExpr, CXXDefaultInitExpr>(expression) ||
             (optParts && llvm::all_of(optParts->initializers, isEmpty) &&
              (optParts->filler == nullptr || isEmpty(optParts->filler)));
    }

    // The expression behind a default isn't one of its children. source_location::current(), for example,
    // gets its location from a default argument.
    bool hasSourceLocationBuiltin(Stmt const* statement)
    {
      if (statement == nullptr)
      {
        return false;
      }

      if (auto const* member = dyn_cast<CXXDefaultInitExpr>(statement); member != nullptr)
      {
        return hasSourceLocationBuiltin(member->getExpr());
      }

      if (auto const* argument = dyn_cast<CXXDefaultArgExpr>(statement); argument != nullptr)
      {
        return hasSourceLocationBuiltin(argument->getExpr());
      }

      auto const* list = dyn_cast<InitListExpr>(statement);
      return isa<SourceLocExpr>(statement) || (list != nullptr && hasSourceLocationBuiltin(list->getArrayFiller())) ||
             llvm::any_of(statement->children(), hasSourceLocationBuiltin);
    }

    // Whether a constructor of the library sets all members of the object. This includes the members of other classes
    // that the object contains, such as the elements of a pair.
    bool canLibrarySetAllMembers(CXXConstructExpr const& construct)
    {
      if (!isEmptyInitialization(construct))
      {
        return !containsClass(construct.getType(), isForeignClass);
      }

      // An empty std::optional has no element.
      return hasQualifiedName(*construct.getConstructor()->getParent(), "std::optional") ||
             !containsClass(construct.getType(),
                            [](CXXRecordDecl const& record)
                            { return isForeignClass(record) && record.hasUserProvidedDefaultConstructor(); });
    }

    // Whether the expression sets every member of the object that it initializes. A constructor or a function from
    // outside the library can leave one unset. So can any expression that this does not know.
    bool canSetAllMembers(Expr const& expression)
    {
      auto const& part = significantPart(expression);

      if (auto const optParts = aggregateParts(part); optParts)
      {
        return llvm::all_of(optParts->initializers, [](Expr const* member) { return canSetAllMembers(*member); }) &&
               (optParts->filler == nullptr || canSetAllMembers(*optParts->filler));
      }

      if (auto const* member = dyn_cast<CXXDefaultInitExpr>(&part); member != nullptr)
      {
        return canSetAllMembers(*member->getExpr());
      }

      if (auto const* construct = dyn_cast<CXXConstructExpr>(&part); construct != nullptr)
      {
        auto const& constructor = *construct->getConstructor();
        return construct->requiresZeroInitialization() ||
               (constructor.isCopyOrMoveConstructor() && !constructor.isUserProvided() &&
                (constructor.isTrivial() || !containsClass(construct->getType(), canCopyWithOwnConstructor))) ||
               (isFromStd(constructor) && canLibrarySetAllMembers(*construct));
      }

      if (auto const* lambda = dyn_cast<LambdaExpr>(&part); lambda != nullptr)
      {
        return llvm::all_of(lambda->capture_inits(),
                            [](Expr const* capture) { return capture == nullptr || canSetAllMembers(*capture); });
      }

      return part.isGLValue() || isa<ImplicitValueInitExpr, CXXScalarValueInitExpr>(part) ||
             !containsClass(part.getType(), isForeignClass);
    }

    bool isEachEquivalent(ArrayRef<Expr const*> before, ArrayRef<Expr const*> after)
    {
      return before.size() == after.size() && llvm::all_of(llvm::zip(before, after),
                                                           [](auto const& pair)
                                                           {
                                                             auto const& [left, right] = pair;
                                                             return isEquivalent(*left, *right);
                                                           });
    }

    // The library has its own overloads of C functions such as strchr, for pointers to constants and to variables. Any
    // other overload can do something else.
    bool isSameFunction(FunctionDecl const& function, FunctionDecl const& other)
    {
      auto const isSameType = [](QualType left, QualType right)
      { return ASTContext::hasSameType(left, right) || (left->isPointerType() && right->isPointerType()); };
      return declaresSameEntity(&function, &other) ||
             (isFromStd(other) && function.getDeclName() == other.getDeclName() &&
              isSameType(function.getReturnType(), other.getReturnType()) &&
              function.getNumParams() == other.getNumParams() &&
              llvm::all_of(llvm::zip(function.parameters(), other.parameters()),
                           [&](auto const& pair)
                           {
                             auto const& [parameter, otherParameter] = pair;
                             return isSameType(parameter->getType(), otherParameter->getType());
                           }));
    }

    bool isEquivalentCall(CallExpr const& before, CallExpr const& after)
    {
      if (auto const *function = before.getDirectCallee(), *other = after.getDirectCallee();
          function == nullptr || other == nullptr || !isSameFunction(*function, *other))
      {
        return false;
      }

      auto const* member = dyn_cast<CXXMemberCallExpr>(&before);
      auto const* otherMember = dyn_cast<CXXMemberCallExpr>(&after);
      return ((member == nullptr && otherMember == nullptr) ||
              (member != nullptr && otherMember != nullptr &&
               isEquivalent(*member->getImplicitObjectArgument(), *otherMember->getImplicitObjectArgument()))) &&
             isEachEquivalent({before.getArgs(), before.getNumArgs()}, {after.getArgs(), after.getNumArgs()});
    }

    // The same kind of expression with equivalent operands.
    bool hasSameStructure(Expr const& before, Expr const& after)
    {
      if (auto const *construct = dyn_cast<CXXConstructExpr>(&before), *other = dyn_cast<CXXConstructExpr>(&after);
          construct != nullptr && other != nullptr)
      {
        return declaresSameEntity(construct->getConstructor(), other->getConstructor()) &&
               (!construct->requiresZeroInitialization() || other->requiresZeroInitialization()) &&
               isEachEquivalent(
                 {construct->getArgs(), construct->getNumArgs()}, {other->getArgs(), other->getNumArgs()});
      }

      if (auto const *cast = dyn_cast<ImplicitCastExpr>(&before), *other = dyn_cast<ImplicitCastExpr>(&after);
          cast != nullptr && other != nullptr)
      {
        return cast->getCastKind() == other->getCastKind() && isEquivalent(*cast->getSubExpr(), *other->getSubExpr());
      }

      // Clang replaces the reference to a constant when it only uses its value.
      if (auto const *reference = dyn_cast<DeclRefExpr>(&before), *other = dyn_cast<DeclRefExpr>(&after);
          reference != nullptr && other != nullptr)
      {
        return reference->getDecl() == other->getDecl();
      }

      if (auto const *member = dyn_cast<MemberExpr>(&before), *other = dyn_cast<MemberExpr>(&after);
          member != nullptr && other != nullptr)
      {
        return member->getMemberDecl() == other->getMemberDecl() && isEquivalent(*member->getBase(), *other->getBase());
      }

      if (auto const *call = dyn_cast<CallExpr>(&before), *other = dyn_cast<CallExpr>(&after);
          call != nullptr && other != nullptr)
      {
        return isEquivalentCall(*call, *other);
      }

      if (auto const *list = dyn_cast<CXXStdInitializerListExpr>(&before),
          *other = dyn_cast<CXXStdInitializerListExpr>(&after);
          list != nullptr && other != nullptr)
      {
        return isEquivalent(*list->getSubExpr(), *other->getSubExpr());
      }

      if (auto const *argument = dyn_cast<CXXDefaultArgExpr>(&before), *other = dyn_cast<CXXDefaultArgExpr>(&after);
          argument != nullptr && other != nullptr)
      {
        return argument->getParam() == other->getParam();
      }

      // Braces could also spread the arguments over the members of a nested aggregate.
      auto const optParts = aggregateParts(before);
      auto const optOtherParts = aggregateParts(after);
      return optParts && optOtherParts && isEachEquivalent(optParts->initializers, optOtherParts->initializers) &&
             (optParts->filler == nullptr) == (optOtherParts->filler == nullptr) &&
             (optParts->filler == nullptr || isEquivalent(*optParts->filler, *optOtherParts->filler));
    }
  } // namespace

  bool isEquivalent(Expr const& before, Expr const& after)
  {
    auto const& left = significantPart(before);
    auto const& right = significantPart(after);

    if (&left == &right)
    {
      return true;
    }

    if (left.getValueKind() != right.getValueKind() ||
        !ASTContext::hasSameUnqualifiedType(left.getType(), right.getType()))
    {
      return false;
    }

    if (hasSameStructure(left, right))
    {
      return true;
    }

    // T() can call a constructor where T{} initializes an aggregate. Defaults then run at the braces instead
    // of at the implicit constructor's definition.
    auto const* construct = dyn_cast<CXXConstructExpr>(&left);
    bool const wasCleared = construct == nullptr || construct->requiresZeroInitialization();
    return isEmptyInitialization(left) && isEmptyInitialization(right) &&
           (construct == nullptr || (!isa<CXXConstructExpr>(right) && !hasSourceLocationBuiltin(&right))) &&
           (!wasCleared || canSetAllMembers(right));
  }
} // namespace clang::tidy::aobus
