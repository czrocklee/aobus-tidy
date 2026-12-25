// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/AST/NestedNameSpecifierBase.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/StringRef.h>

#include <optional>

namespace clang
{
  class ASTContext;
  class CallExpr;
  class FunctionDecl;
  class LangOptions;
} // namespace clang

namespace clang::tidy::aobus
{
  class LookupIndex;

  // CheckedFunctions narrows diagnostics, not the set of names reserved for std::.
  bool isCStandardLibraryFunction(llvm::StringRef name);

  // Some C library functions joined the C++ library after C++98.
  bool isInStandardNamespace(llvm::StringRef name, LangOptions const& languageOptions);

  struct ExternalCall final
  {
    FunctionDecl const* function = nullptr;
    NestedNameSpecifierLoc qualifier;
    SourceLocation nameLocation;
    bool isFoundThroughStd = false;
  };

  // A direct call to a global function declared outside the main file, which is
  // our proxy for an external API, including declarations in project headers.
  // Template definitions qualify if substitution cannot select another function.
  std::optional<ExternalCall> externalCall(CallExpr const& call, ASTContext const& context, LookupIndex& index);

  // Whether std::name could select another overload for these arguments. Only for calls that compareWithStdCall cannot
  // answer: those that depend on a template parameter or lack the C++ header.
  bool canStdOverloadDiffer(CallExpr const& call, FunctionDecl const& function, ASTContext const& context);
} // namespace clang::tidy::aobus
