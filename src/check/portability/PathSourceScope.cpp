// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "PathSourceScope.h"

#include "analysis/FilePaths.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/Basic/FileManager.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>
#include <llvm/Support/FileSystem.h>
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
#include <llvm/Support/VirtualFileSystem.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <tuple>

namespace clang::tidy::aobus
{
  namespace
  {
    // Two leading slashes name a network share on Windows, but have no special meaning on other platforms.
    llvm::StringRef singleSlash(llvm::StringRef path)
    {
      return llvm::sys::path::is_style_posix(llvm::sys::path::Style::native) && path.starts_with("//")
               ? path.drop_front(path.find_first_not_of('/') - 1)
               : path;
    }

    std::string normalize(llvm::StringRef text)
    {
      auto path = PathBuffer{text};
      std::ranges::replace(path, '\\', '/');
      std::ignore = llvm::sys::path::remove_dots(path, true, llvm::sys::path::Style::posix);

      while (path.size() > 1 && path.back() == '/')
      {
        path.pop_back();
      }

      return path.str().str();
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
      auto const optRoot = value.getAsString().transform(singleSlash);

      if (!optRoot || optRoot->contains('\0') ||
          (!llvm::sys::path::is_absolute(*optRoot, llvm::sys::path::Style::posix) &&
           !llvm::sys::path::is_absolute(*optRoot, llvm::sys::path::Style::windows_backslash)))
      {
        continue;
      }

      bool const windows =
        (optRoot->size() >= 2 && (*optRoot)[1] == ':') || optRoot->starts_with("//") || optRoot->starts_with(R"(\\)");
      auto real = PathBuffer{};
      _roots.push_back({
        .path = normalize(*optRoot),
        .realPath = normalize(llvm::sys::fs::real_path(*optRoot, real) ? *optRoot : llvm::StringRef{real}),
        .windows = windows,
      });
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

  PathSourceScope::RelativeLocation PathSourceScope::relativeLocation(llvm::StringRef filename,
                                                                      std::string Root::* member) const
  {
    auto res = RelativeLocation{};
    std::size_t longest = 0;

    for (auto const& entry : _roots)
    {
      auto const root = llvm::StringRef{entry.*member};
      auto path = filename;

      if (root.size() <= longest || !(entry.windows ? path.consume_front_insensitive(root) : path.consume_front(root)))
      {
        continue;
      }

      if (!root.ends_with('/') && !path.consume_front("/"))
      {
        continue;
      }

      longest = root.size();
      res = {.path = path, .windows = entry.windows};
    }

    return res;
  }

  bool PathSourceScope::shouldCheck(SourceManager const& sourceManager, SourceLocation loc) const
  {
    if (loc.isInvalid())
    {
      return false;
    }

    // A line marker can change system-header status within a single file.
    auto const spelling = sourceManager.getSpellingLoc(loc);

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
    auto& files = sourceManager.getFileManager();
    auto const absolute = optFile ? absolutePath(*optFile, files) : PathBuffer{};
    auto const filename = singleSlash(absolute);
    auto real = PathBuffer{};
    auto location = relativeLocation(filename, &Root::path);

    // The root or the file can be behind a link.
    if (location.path.empty() && optFile && !files.getVirtualFileSystem().getRealPath(filename, real))
    {
      location = relativeLocation(real, &Root::realPath);
    }

    // Only an unambiguous root-relative spelling can grant an exemption.
    auto const excluded = [this](llvm::StringRef path)
    { return _excluded.match(path) && (_includedPattern.empty() || !_included.match(path)); };
    bool const check =
      location.path.empty() || !(location.windows ? excluded(location.path.lower()) : excluded(location.path));

    if (fileId.isValid())
    {
      _cachedFileId = fileId;
      _cachedShouldCheck = check;
    }

    return check;
  }
} // namespace clang::tidy::aobus
