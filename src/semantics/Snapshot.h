// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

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
    /// Everything but the standard library. This takes longer, and the text only shows whether something differs and
    /// which of the given classes and files it names.
    AllFiles,
  };

  /// What another version of the source would replace.
  struct Replaced final
  {
    std::vector<std::string> classNames;
    std::vector<std::string> files;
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
    /// Whether the description covers everything. The name of a type can be too long to write.
    bool isComplete = true;
  };

  Snapshot takeSnapshot(Sema& sema, Replaced const& replaced, Extent extent);

  /// Both versions of each entry that differs. An incomplete snapshot is a difference.
  std::vector<std::string> findDifferences(Snapshot const& before, Snapshot const& after);
} // namespace clang::tidy::aobus
