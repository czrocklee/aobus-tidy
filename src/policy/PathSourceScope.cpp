// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "PathSourceScope.h"

#include "support/FilePaths.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>
#ifdef _MSC_VER
// LLVM's JSON numeric accessors trigger narrowing warnings under MSVC /W4.
#pragma warning(push)
#pragma warning(disable : 4244)
#endif
#include <llvm/Support/JSON.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include <llvm/Support/Path.h>

#include <algorithm>
#include <cstddef>
#include <tuple>

namespace clang::tidy::aobus
{
  namespace
  {
    void normalize(PathBuffer& path)
    {
      std::ranges::replace(path, '\\', '/');
      std::ignore = llvm::sys::path::remove_dots(path, true, llvm::sys::path::Style::posix);
    }
  } // namespace

  PathSourceScope::PathSourceScope(ClangTidyCheck const& check, ClangTidyCheck::OptionsView const& options)
    : _sourceRootsJson{options.get("SourceRoots", "[]").str()}
    , _excludedPattern{options.get("ExcludedPathPattern", "").str()}
    , _includedPattern{options.get("IncludedPathPattern", "").str()}
    , _excluded{_excludedPattern}
    , _included{_includedPattern}
  {
    if (!_excludedPattern.empty() && !_excluded.isValid())
    {
      check.configurationDiag("invalid ExcludedPathPattern");
      return;
    }

    if (!_includedPattern.empty() && !_included.isValid())
    {
      check.configurationDiag("invalid IncludedPathPattern");
      return;
    }

    auto parsed = llvm::json::parse(_sourceRootsJson);

    if (!parsed)
    {
      check.configurationDiag("invalid SourceRoots JSON: %0") << llvm::toString(parsed.takeError());
      return;
    }

    auto const* roots = parsed->getAsArray();

    if (roots == nullptr)
    {
      check.configurationDiag("invalid SourceRoots: expected a JSON array of path strings");
      return;
    }

    for (auto const& value : *roots)
    {
      auto const optRoot = value.getAsString();

      if (!optRoot || optRoot->contains('\0') ||
          (!llvm::sys::path::is_absolute(*optRoot, llvm::sys::path::Style::posix) &&
           !llvm::sys::path::is_absolute(*optRoot, llvm::sys::path::Style::windows_backslash)))
      {
        continue;
      }

      bool const windows =
        (optRoot->size() >= 2 && (*optRoot)[1] == ':') || optRoot->starts_with("//") || optRoot->starts_with(R"(\\)");
      auto normalized = PathBuffer{*optRoot};
      normalize(normalized);

      while (normalized.size() > 1 && normalized.back() == '/')
      {
        normalized.pop_back();
      }

      _roots.push_back({.path = normalized.str().str(), .windows = windows});
    }

    if (_roots.size() != roots->size())
    {
      check.configurationDiag("invalid SourceRoots entry: expected an absolute path string");
    }
  }

  void PathSourceScope::storeOptions(ClangTidyCheck::OptionsView const& view,
                                     ClangTidyOptions::OptionMap& options) const
  {
    view.store(options, "SourceRoots", _sourceRootsJson);
    view.store(options, "ExcludedPathPattern", _excludedPattern);
    view.store(options, "IncludedPathPattern", _includedPattern);
  }

  bool PathSourceScope::shouldCheck(SourceManager const& sourceManager, SourceLocation location) const
  {
    if (location.isInvalid())
    {
      return false;
    }

    // A line marker can change system-header status within a single file.
    auto const spelling = sourceManager.getSpellingLoc(location);

    if (sourceManager.isInSystemHeader(spelling))
    {
      return false;
    }

    if (_roots.empty() || _excludedPattern.empty())
    {
      return true;
    }

    auto const fileId = sourceManager.getFileID(spelling);

    if (fileId.isValid() && fileId == _cachedFileId)
    {
      return _cachedShouldCheck;
    }

    auto const optFile = sourceManager.getFileEntryRefForID(fileId);
    auto const filename = optFile ? absolutePath(*optFile, sourceManager.getFileManager()) : PathBuffer{};
    auto relative = llvm::StringRef{};
    std::size_t longest = 0;
    bool windows = false;

    for (auto const& entry : _roots)
    {
      auto const root = llvm::StringRef{entry.path};
      auto path = filename.str();

      if (root.size() <= longest || !(entry.windows ? path.consume_front_insensitive(root) : path.consume_front(root)))
      {
        continue;
      }

      if (!root.ends_with('/') && !path.consume_front("/"))
      {
        continue;
      }

      longest = root.size();
      relative = path;
      windows = entry.windows;
    }

    // Only an unambiguous root-relative spelling can grant an exemption.
    auto const excluded = [this](llvm::StringRef path)
    { return _excluded.match(path) && (_includedPattern.empty() || !_included.match(path)); };
    bool const check = relative.empty() || !(windows ? excluded(relative.lower()) : excluded(relative));

    if (fileId.isValid())
    {
      _cachedFileId = fileId;
      _cachedShouldCheck = check;
    }

    return check;
  }
} // namespace clang::tidy::aobus
