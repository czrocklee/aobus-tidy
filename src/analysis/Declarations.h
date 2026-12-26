// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

namespace clang
{
  class Decl;
  class ParmVarDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  // Whether the parameter only belongs to a type such as void (*)(int code), not to a function, block or requirement.
  bool isInFunctionType(ParmVarDecl const& parameter);

  // Includes declarations inside an instantiation. This query can build the parent map for the whole translation unit.
  bool isInstantiatedDeclaration(Decl const& declaration);

  // Whether namespace std contains the declaration, even through a class or a nested namespace.
  bool isFromStd(Decl const& declaration);
} // namespace clang::tidy::aobus
