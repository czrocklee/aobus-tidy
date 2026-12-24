// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

namespace clang
{
  class CXXRecordDecl;
  class QualType;
} // namespace clang

namespace clang::tidy::aobus
{
  /// For a dependent specialization, this can be the primary template's record,
  /// not the specialization that instantiation will select.
  CXXRecordDecl const* sourceKnownRecord(QualType type);

  /// Checks constructor signatures, not viability for a particular initializer.
  bool hasInitializerListConstructor(CXXRecordDecl const& record);
} // namespace clang::tidy::aobus
