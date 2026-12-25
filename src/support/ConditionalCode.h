// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#pragma once

#include <clang/Basic/LangOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/StringMap.h>
#include <llvm/ADT/StringRef.h>

#include <cstdint>
#include <vector>

namespace clang
{
  class Preprocessor;
  class SourceManager;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Source text that the AST does not show, because it depends on the configuration:
  /// skipped preprocessor branches and arguments that a macro might drop.
  class ConditionalCode final
  {
  public:
    /// Starts recording. This object must outlive the preprocessor.
    void attach(Preprocessor& pp);

    /// Whether an #if, #else, #endif or similar directive separates two locations in one file.
    bool isDividedBetween(SourceLocation begin, SourceLocation end);

    /// Whether the text after begin, up to end, can use the name in another configuration.
    bool canMention(llvm::StringRef name, SourceLocation begin, SourceLocation end);

  private:
    class Recorder;

    struct File final
    {
      // Offsets, sorted by index().
      std::vector<std::uint32_t> directives;
      std::vector<SourceRange> hiddenRanges;
      // Sorted offsets of the identifiers in the hidden ranges.
      llvm::StringMap<std::vector<std::uint32_t>> identifiers;
      bool isIndexed = false;
    };

    void index(File& file) const;

    SourceManager const* _sourceManager = nullptr;
    LangOptions _langOptions;
    llvm::DenseMap<FileID, File> _files;
  };
} // namespace clang::tidy::aobus
