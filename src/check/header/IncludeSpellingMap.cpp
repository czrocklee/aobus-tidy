// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#include "IncludeSpellingMap.h"

#include "analysis/FilePaths.h"

#include <clang/Basic/FileEntry.h>
#include <clang/Basic/FileManager.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/FormatVariadic.h>
#ifdef _MSC_VER
// LLVM's JSON numeric accessors instantiate narrowing conversions under MSVC /W4.
#pragma warning(push)
#pragma warning(disable : 4244)
#endif
#include <llvm/Support/JSON.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/Path.h>
#include <llvm/Support/VirtualFileSystem.h>

#ifdef _WIN32
#include <algorithm>
#endif
#include <cctype>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

namespace clang::tidy::aobus
{
  namespace
  {
    std::string pathKey(llvm::StringRef name)
    {
      auto path = PathBuffer{name};
#ifdef _WIN32
      // make_preferred also expands a leading '~', which is literal in map keys.
      std::ranges::replace(path, '\\', '/');
#endif
      std::ignore = llvm::sys::path::remove_dots(path, true, llvm::sys::path::Style::posix);
#ifdef _WIN32
      return path.str().lower();
#else
      return path.str().str();
#endif
    }

    bool isDotPath(llvm::StringRef name)
    {
      auto const key = pathKey(name);
      return !containsParentDirectory(name) && (key.empty() || key == ".");
    }

    std::string directoryKey(llvm::StringRef name)
    {
      auto key = pathKey(name);

      if (!key.ends_with('/'))
      {
        key.push_back('/');
      }

      return key;
    }

    std::string realDirectoryKey(llvm::StringRef name)
    {
      auto path = PathBuffer{};
      return directoryKey(llvm::sys::fs::real_path(name, path) ? name : path.str());
    }

    bool containsControlCharacter(llvm::StringRef text)
    {
      return llvm::any_of(
        text, [](char character) { return std::iscntrl(static_cast<unsigned char>(character)) != 0; });
    }

    // One map can serve several platforms, whose absolute paths look different.
    bool isForeignPath(llvm::StringRef path)
    {
      using llvm::sys::path::Style;
      return !llvm::sys::path::is_absolute(path) &&
             (llvm::sys::path::is_absolute(path, Style::posix) || llvm::sys::path::is_absolute(path, Style::windows));
    }

    template<class... Args>
    llvm::Error invalid(char const* format, Args&&... args)
    {
      return llvm::createStringError(llvm::formatv(format, std::forward<Args>(args)...).str());
    }

    /// The spelling of a path, if both are valid.
    llvm::Expected<llvm::StringRef> spellingOf(std::string const& source,
                                               llvm::StringRef key,
                                               llvm::json::Value const& value)
    {
      // Folding '..' can erase a drive prefix (C:/../a.h) or expose one (dir/../C:/a.h).
      if (key.empty() || llvm::StringRef{source}.contains('\0') || llvm::sys::path::has_root_path(source) ||
          llvm::sys::path::has_root_path(key) || key == ".." || key.starts_with("../"))
      {
        return invalid("path '{0}' is not relative to a root", source);
      }

      auto const spelling = value.getAsString().value_or("");

      if (containsControlCharacter(spelling))
      {
        return invalid("spelling of '{0}' contains a control character", source);
      }

      // Delimiters and backslashes are not part of a portable header name.
      if (spelling.empty() || spelling.trim() != spelling || spelling.find_first_of("<>\"\\") != llvm::StringRef::npos)
      {
        return invalid(
          "spelling '{0}' of '{1}' must be a header name without delimiters or backslashes", spelling, source);
      }

      return spelling;
    }
  } // namespace

  llvm::Error IncludeSpellingMap::load(llvm::StringRef filename)
  {
    auto expanded = expandPathVariables(filename);

    if (!expanded)
    {
      return expanded.takeError();
    }

    if (expanded->contains('\0'))
    {
      return invalid("filename contains a NUL character");
    }

    auto input = llvm::MemoryBuffer::getFile(*expanded);

    if (!input)
    {
      return llvm::errorCodeToError(input.getError());
    }

    auto parsed = llvm::json::parse((*input)->getBuffer());

    if (!parsed)
    {
      return parsed.takeError();
    }

    auto const* doc = parsed->getAsObject();
    auto const* roots = doc != nullptr ? doc->getArray("roots") : nullptr;
    auto const* paths = doc != nullptr ? doc->getObject("paths") : nullptr;

    if (roots == nullptr || roots->empty() || paths == nullptr)
    {
      return invalid("expected a nonempty 'roots' array and a 'paths' object");
    }

    auto map = IncludeSpellingMap{};
    auto mapPath = PathBuffer{*expanded};

    if (auto const error = llvm::sys::fs::make_absolute(mapPath); error)
    {
      return llvm::errorCodeToError(error);
    }

    for (auto const& root : *roots)
    {
      auto const optRoot = root.getAsString();

      if (!optRoot || optRoot->empty() || optRoot->contains('\0'))
      {
        return invalid("each root must be a path string");
      }

      if (isForeignPath(*optRoot))
      {
        continue;
      }

      bool const isRelative = !llvm::sys::path::is_absolute(*optRoot);

      if (isRelative && !isDotPath(*optRoot))
      {
        return invalid("root '{0}' is neither '.' nor absolute", *optRoot);
      }

      auto const directory = isRelative ? llvm::sys::path::parent_path(mapPath) : *optRoot;
      auto path = directoryKey(directory);
      auto realPath = realDirectoryKey(directory);

      // Keep the alias for longest-root matching unless folding link/.. changed the directory.
      if (path != realPath && containsParentDirectory(directory) && !llvm::sys::fs::equivalent(path, realPath))
      {
        path = realPath;
      }

      map._roots.push_back({.path = std::move(path), .realPath = std::move(realPath)});
    }

    for (auto const& [source, value] : *paths)
    {
      auto const key = pathKey(source.str());
      auto spelling = spellingOf(source.str(), key, value);

      if (!spelling)
      {
        return spelling.takeError();
      }

      if (auto const [it, inserted] = map._paths.try_emplace(key, spelling->str());
          !inserted && it->second != *spelling)
      {
        return invalid("path '{0}' has several spellings", source.str());
      }
    }

    *this = std::move(map);
    return llvm::Error::success();
  }

  llvm::StringRef IncludeSpellingMap::lookup(FileEntryRef file, FileManager& files) const
  {
    if (_paths.empty())
    {
      return {};
    }

    auto const find = [this](llvm::StringRef path, auto member) -> std::optional<llvm::StringRef>
    {
      // The most specific root wins even if its relative path has no mapping.
      auto optRelative = std::optional<llvm::StringRef>{};

      for (auto const& root : _roots)
      {
        if (auto relative = path;
            relative.consume_front(root.*member) && (!optRelative || relative.size() < optRelative->size()))
        {
          optRelative = relative;
        }
      }

      if (!optRelative)
      {
        return std::nullopt;
      }

      auto const entry = _paths.find(*optRelative);
      return entry == _paths.end() ? llvm::StringRef{} : llvm::StringRef{entry->second};
    };

    auto const path = absolutePath(file, files);

    if (auto const optSpelling = find(pathKey(path), &Root::path); optSpelling)
    {
      return *optSpelling;
    }

    auto real = PathBuffer{};

    if (files.getVirtualFileSystem().getRealPath(path, real))
    {
      return {};
    }

    return find(pathKey(real), &Root::realPath).value_or(llvm::StringRef{});
  }
} // namespace clang::tidy::aobus
