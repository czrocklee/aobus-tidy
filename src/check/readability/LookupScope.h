// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#pragma once

#include <clang/Sema/Scope.h>

namespace clang
{
  class DeclContext;
  class Expr;
  class Sema;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Restores active using-directives for unqualified lookup after parsing. Inspect local types and
  /// imports in get()->decls() separately: they are no longer in Clang's identifier resolver.
  class LookupScope final
  {
  public:
    LookupScope(Sema& sema, DeclContext* enclosing, Expr const& use);

    Scope* get() { return &_local; }

  private:
    Scope _enclosing;
    Scope _local;
  };
} // namespace clang::tidy::aobus
