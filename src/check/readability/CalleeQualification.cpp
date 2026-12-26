// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "CalleeQualification.h"

#include "QualifiedCall.h"
#include "analysis/Declarations.h"
#include "analysis/LookupIndex.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/DeclarationName.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/NestedNameSpecifier.h> // NOLINT(misc-include-cleaner) -- inline location accessors
#include <clang/AST/NestedNameSpecifierBase.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/Type.h>
#include <clang/Basic/Builtins.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Tooling/Inclusions/StandardLibrary.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>

#include <algorithm>
#include <cstdint>
#include <optional>

namespace clang::tidy::aobus
{
  namespace
  {
    std::optional<tooling::stdlib::Header> cHeader(llvm::StringRef name)
    {
      return tooling::stdlib::Symbol::named("", name, tooling::stdlib::Lang::C)
        .and_then(&tooling::stdlib::Symbol::header);
    }

    bool isMathFunction(llvm::StringRef name)
    {
      auto const optHeader = cHeader(name);
      return optHeader && optHeader->name() == "<math.h>";
    }

    bool isStdNamespace(NestedNameSpecifier qualifier)
    {
      return qualifier && qualifier.getKind() == NestedNameSpecifier::Kind::Namespace &&
             qualifier.getAsNamespaceAndPrefix().Namespace->getNamespace()->isStdNamespace();
    }

    // The C++ library's own headers also import names into the global namespace.
    bool isWrittenStdImport(NamedDecl const* found, SourceManager const& sm)
    {
      auto const* shadow = dyn_cast<UsingShadowDecl>(found);
      auto const* import = shadow != nullptr ? dyn_cast<UsingDecl>(shadow->getIntroducer()) : nullptr;
      return import != nullptr && !sm.isInSystemHeader(import->getLocation()) && isStdNamespace(import->getQualifier());
    }

    DeclContextLookupResult lookupInStd(DeclarationName name, ASTContext const& context)
    {
      auto const identifier = context.Idents.find("std");

      if (identifier == context.Idents.end())
      {
        return {};
      }

      for (auto const* declaration : context.getTranslationUnitDecl()->lookup(identifier->second))
      {
        if (auto const* ns = dyn_cast<NamespaceDecl>(declaration); ns != nullptr)
        {
          return ns->lookup(name);
        }
      }

      return {};
    }

    // Argument-dependent lookup during substitution could find another function
    // for a value, or for a pointer if some namespace declares one.
    bool canSubstitutionSelectAnother(CallExpr const& call, FunctionDecl const& function, LookupIndex& index)
    {
      if (!isTypeDependentCall(call))
      {
        return false;
      }

      auto const& context = function.getASTContext();
      auto const name = function.getDeclName();
      auto const isAnother = [&function](NamedDecl const& found)
      {
        auto const* other = found.getUnderlyingDecl()->getAsFunction();
        return other != nullptr && !declaresSameEntity(other, &function);
      };

      // Namespace std has overloads of its own C functions, which its check examines.
      if (index.hasNamespaceMember(context, name, isAnother) || index.hasTemplateFriend(context, name, isAnother) ||
          (!isCStandardLibraryFunction(function.getName()) &&
           llvm::any_of(lookupInStd(name, context), [&](NamedDecl const* found) { return isAnother(*found); })))
      {
        return true;
      }

      return llvm::any_of(llvm::enumerate(call.arguments()),
                          [&function](auto const& item)
                          {
                            auto const& [index, argument] = item;
                            auto const* source = argument->IgnoreParenImpCasts();
                            auto const* address = dyn_cast<UnaryOperator>(source);
                            bool const isPointer = source->getType()->isPointerType() ||
                                                   (address != nullptr && address->getOpcode() == UO_AddrOf);
                            return argument->isTypeDependent() &&
                                   (!isPointer || index >= function.getNumParams() ||
                                    !function.getParamDecl(index)->getType()->isVoidPointerType());
                          });
    }
  } // namespace

  bool isCStandardLibraryFunction(llvm::StringRef name)
  {
    using tooling::stdlib::Symbol;

    // Clang 23 omits remove from the C++ index and these other functions from the C index.
    if (llvm::is_contained({"remove", "abort", "_Exit", "div", "ldiv", "lldiv", "imaxdiv", "c8rtomb", "mbrtoc8"}, name))
    {
      return true;
    }

    // Symbol also indexes types and the removed std::gets.
    if (name.ends_with("_t") || llvm::is_contained({"FILE", "jmp_buf", "lconv", "timespec", "tm", "gets"}, name))
    {
      return false;
    }

    auto const optCHeader = cHeader(name);
    auto const optCppHeader = Symbol::named("std::", name).and_then(&Symbol::header);

    if (!optCHeader || !optCppHeader)
    {
      return false;
    }

    // Match <foo.h> to <cfoo>, not unrelated names such as <threads.h>'s call_once and std::call_once.
    auto cName = optCHeader->name();
    auto cppName = optCppHeader->name();
    return cName.consume_front("<") && cName.consume_back(".h>") && cppName.consume_front("<c") &&
           cppName.consume_back(">") && cName == cppName;
  }

  bool isInStandardNamespace(llvm::StringRef name, LangOptions const& languageOptions)
  {
    if (llvm::is_contained({"c8rtomb", "mbrtoc8"}, name))
    {
      return languageOptions.CPlusPlus20;
    }

    if (llvm::is_contained({"aligned_alloc", "timespec_get"}, name))
    {
      return languageOptions.CPlusPlus17;
    }

    if (languageOptions.CPlusPlus11)
    {
      return true;
    }

    if (isMathFunction(name))
    {
      return llvm::is_contained(
        {
          "acos",  "asin",  "atan",  "atan2", "ceil", "cos", "cosh", "exp",  "fabs", "fmod", "log",
          "log10", "floor", "frexp", "ldexp", "modf", "pow", "sin",  "sinh", "sqrt", "tan",  "tanh",
        },
        name);
    }

    if (auto const optHeader = cHeader(name);
        optHeader && llvm::is_contained({"<fenv.h>", "<inttypes.h>", "<uchar.h>"}, optHeader->name()))
    {
      return false;
    }

    return !llvm::is_contained(
      {
        "_Exit",    "at_quick_exit", "atoll",   "imaxdiv", "isblank",  "iswblank", "lldiv",    "llabs",  "quick_exit",
        "snprintf", "strtof",        "strtold", "strtoll", "strtoull", "vfscanf",  "vfwscanf", "vscanf", "vsnprintf",
        "vsscanf",  "vswscanf",      "vwscanf", "wcstof",  "wcstold",  "wcstoll",  "wcstoull",
      },
      name);
  }

  std::optional<ExternalCall> externalCall(CallExpr const& call, LookupIndex& index)
  {
    auto result = ExternalCall{.call = &call};
    NamedDecl const* found = nullptr;
    auto const* callee = call.getCallee()->IgnoreParenImpCasts();

    if (auto const* reference = dyn_cast<DeclRefExpr>(callee); reference != nullptr)
    {
      found = reference->getFoundDecl();
      result.qualifier = reference->getQualifierLoc();
      result.nameLocation = reference->getLocation();
    }
    else if (auto const* lookup = dyn_cast<UnresolvedLookupExpr>(callee);
             lookup != nullptr && lookup->getNumDecls() == 1)
    {
      found = *lookup->decls_begin();
      result.qualifier = lookup->getQualifierLoc();
      result.nameLocation = lookup->getNameLoc();
    }

    if (found == nullptr)
    {
      return std::nullopt;
    }

    result.function = dyn_cast<FunctionDecl>(found->getUnderlyingDecl());

    if (result.function == nullptr || result.function->getIdentifier() == nullptr ||
        result.function->getName().starts_with("__builtin_"))
    {
      return std::nullopt;
    }

    // Only a system header declares a C library function without C linkage: glibc
    // overloads strchr for const char*, with the C function's symbol. <stdlib.h>
    // can also import the C++ overloads of a C function, and templates such as the
    // abs of std::complex, which has no counterpart in C.
    auto const& context = result.function->getASTContext();
    auto const& sm = context.getSourceManager();
    auto const* scope = result.function->getDeclContext()->getRedeclContext();
    bool const isImported = isa<UsingShadowDecl>(found) && !result.function->isTemplateInstantiation() &&
                            isCStandardLibraryFunction(result.function->getName()) && isFromStd(*result.function);

    if (bool const isGlobal = scope->isTranslationUnit() && sm.isInSystemHeader(result.function->getLocation());
        result.function->isExternC() ? !scope->isTranslationUnit() && !scope->isStdNamespace()
                                     : !isGlobal && !isImported)
    {
      return std::nullopt;
    }

    auto const begin = result.qualifier ? result.qualifier.getBeginLoc() : result.nameLocation;

    if (call.getBeginLoc().isMacroID() || begin.isMacroID() || result.nameLocation.isMacroID() ||
        sm.isInSystemHeader(begin) ||
        std::ranges::any_of(result.function->redecls(),
                            [&sm](auto const* declaration) { return sm.isInMainFile(declaration->getLocation()); }))
    {
      return std::nullopt;
    }

    // Compiler intrinsics are not an API, although some headers declare them with C linkage.
    if (auto const builtin = result.function->getBuiltinID(); context.BuiltinInfo.isTSBuiltin(builtin))
    {
      return std::nullopt;
    }

    if (!result.qualifier && canSubstitutionSelectAnother(call, *result.function, index))
    {
      return std::nullopt;
    }

    result.isFoundThroughStd =
      isStdNamespace(result.qualifier.getNestedNameSpecifier()) || isWrittenStdImport(found, sm);
    return result;
  }

  bool canStdOverloadDiffer(ExternalCall const& candidate)
  {
    auto const& call = *candidate.call;
    auto const& function = *candidate.function;
    auto const& context = function.getASTContext();
    auto const overloads = lookupInStd(function.getDeclName(), context);
    auto const isOverloadedOn = [&](std::uint32_t index)
    {
      // Without the C++ header, rely on the functions that it is known to overload.
      if (overloads.empty())
      {
        return isMathFunction(function.getName()) || llvm::is_contained({"abs", "div"}, function.getName());
      }

      return std::ranges::any_of(overloads,
                                 [&](NamedDecl const* found)
                                 {
                                   auto const* overload = dyn_cast<FunctionDecl>(found->getUnderlyingDecl());
                                   return isa<FunctionTemplateDecl>(found->getUnderlyingDecl()) ||
                                          (overload != nullptr && (index >= overload->getNumParams() ||
                                                                   !ASTContext::hasSameUnqualifiedType(
                                                                     overload->getParamDecl(index)->getType(),
                                                                     function.getParamDecl(index)->getType())));
                                 });
    };

    for (std::uint32_t index = 0; index < std::min(call.getNumArgs(), function.getNumParams()); ++index)
    {
      auto const parameter = function.getParamDecl(index)->getType();

      if (!parameter->isArithmeticType())
      {
        continue;
      }

      // A class can have several conversion functions, and a braced argument has no type of its own.
      auto const& argument = *call.getArg(index)->IgnoreUnlessSpelledInSource();
      auto type = argument.getType();

      if (!type->isDependentType() && context.isPromotableIntegerType(type))
      {
        type = context.getPromotedIntegerType(type);
      }

      if ((isa<InitListExpr>(argument) || !ASTContext::hasSameUnqualifiedType(type, parameter)) &&
          isOverloadedOn(index))
      {
        return true;
      }
    }

    return false;
  }
} // namespace clang::tidy::aobus
