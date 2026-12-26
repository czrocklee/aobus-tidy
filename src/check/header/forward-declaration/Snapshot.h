// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/StringMap.h>

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace clang
{
  class Sema;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Which code a snapshot describes, apart from the template instantiations that can look into the given classes.
  enum class Extent : std::uint8_t
  {
    MainFile,
    /// Also compare non-system declarations and library instantiations involving user types.
    AllFiles,
  };

  /// What the code means to Clang, as text that can be compared with another analysis of almost the same source. What
  /// depends on a template parameter shows only in the instantiations.
  struct Snapshot final
  {
    /// A file can declare something several times, or the program can contain the file several times.
    using Entries = llvm::StringMap<std::set<std::string>>;

    /// The declarations of the main file, with their locations.
    Entries declarations;
    /// Template instantiations and the declarations of other files. An analysis can lack some that it does not need.
    Entries others;
    /// Definitions that can run code at startup or exit, in translation unit order across file boundaries.
    std::vector<std::string> lifetimeEffects;
    /// Whether the description covers everything. The name of a type can be too long to write.
    bool isComplete = true;
  };

  Snapshot takeSnapshot(Sema& sema, llvm::ArrayRef<std::string> classNames, Extent extent);

  bool hasSameMeaning(Snapshot const& before, Snapshot const& after);
} // namespace clang::tidy::aobus
