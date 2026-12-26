// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "IncludeGraph.h"

#include <clang/Basic/FileEntry.h>
#include <clang/Basic/IdentifierTable.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/MacroArgs.h>
#include <clang/Lex/MacroInfo.h>
#include <clang/Lex/PPCallbacks.h>
#include <clang/Lex/Preprocessor.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringRef.h>

#include <memory>

namespace clang::tidy::aobus
{
  namespace
  {
    // Extra tokens ignored by the preprocessor would become ordinary code after the declaration.
    bool isDirectiveEnd(StringRef rest)
    {
      auto tail = rest.take_front(rest.find_first_of("\r\n")).trim();

      while (tail.consume_front("/*"))
      {
        auto const end = tail.find("*/");

        if (end == StringRef::npos)
        {
          return false;
        }

        tail = tail.drop_front(end + 2).ltrim();
      }

      return tail.empty() || (tail.starts_with("//") && !tail.ends_with('\\') && !tail.ends_with(R"(??/)"));
    }
  } // namespace

  class IncludeGraph::Observer final : public PPCallbacks
  {
  public:
    Observer(SourceManager const& sources, IncludeGraph& graph)
      : _sources{sources}, _graph{graph}
    {
    }

    void InclusionDirective(SourceLocation hash,
                            Token const& token,
                            StringRef name,
                            bool isAngled,
                            CharSourceRange range,
                            OptionalFileEntryRef file,
                            StringRef /*searchPath*/,
                            StringRef /*relativePath*/,
                            Module const* suggestedModule,
                            bool wasModuleImported,
                            SrcMgr::CharacteristicKind /*kind*/) override
    {
      if (!file)
      {
        return;
      }

      auto const* provider = &file->getFileEntry();
      _graph._includes[fileOf(hash)].insert(provider);

      if (_sources.isWrittenInMainFile(hash))
      {
        // Count even unsupported directives and includes skipped by a header guard.
        auto const [entry, first] = _graph._directIncludes.try_emplace(provider);
        auto const* directive = token.getIdentifierInfo();
        entry->second = first && directive != nullptr && directive->getPPKeywordID() == tok::pp_include &&
                            suggestedModule == nullptr && !wasModuleImported
                          ? directiveRange(hash, name, isAngled, range)
                          : CharSourceRange{};
      }
    }

    void MacroExpands(Token const& name,
                      MacroDefinition const& macro,
                      SourceRange /*range*/,
                      MacroArgs const* /*args*/) override
    {
      recordUse(name, macro);
    }

    void Defined(Token const& name, MacroDefinition const& macro, SourceRange /*range*/) override
    {
      recordCondition(name, macro);
    }
    void Ifdef(SourceLocation /*loc*/, Token const& name, MacroDefinition const& macro) override
    {
      recordCondition(name, macro);
    }
    void Ifndef(SourceLocation /*loc*/, Token const& name, MacroDefinition const& macro) override
    {
      recordCondition(name, macro);
    }
    void Elifdef(SourceLocation /*loc*/, Token const& name, MacroDefinition const& macro) override
    {
      recordCondition(name, macro);
    }
    void Elifndef(SourceLocation /*loc*/, Token const& name, MacroDefinition const& macro) override
    {
      recordCondition(name, macro);
    }

    void MacroUndefined(Token const& name, MacroDefinition const& /*macro*/, MacroDirective const* /*undef*/) override
    {
      _graph._conditions.erase(name.getIdentifierInfo());
    }

  private:
    CharSourceRange directiveRange(SourceLocation hash, StringRef name, bool isAngled, CharSourceRange range) const
    {
      if (range.isInvalid() || range.isTokenRange() || range.getBegin().isMacroID() || range.getEnd().isMacroID() ||
          !_sources.isWrittenInMainFile(range.getBegin()) || !_sources.isWrittenInMainFile(range.getEnd()))
      {
        return {};
      }

      auto const buffer = _sources.getBufferData(_sources.getMainFileID());
      auto const begin = _sources.getFileOffset(range.getBegin());
      auto const end = _sources.getFileOffset(range.getEnd());
      auto spelling = buffer.slice(begin, end);

      // Keep the line numbers of code after the replacement, including uses of __LINE__.
      if (buffer.slice(_sources.getFileOffset(hash), end).find_first_of("\r\n") != StringRef::npos ||
          !spelling.consume_front(isAngled ? "<" : "\"") || !spelling.consume_back(isAngled ? ">" : "\"") ||
          spelling != name || !isDirectiveEnd(buffer.drop_front(end)))
      {
        return {};
      }

      return CharSourceRange::getCharRange(hash, range.getEnd());
    }

    FileEntry const* fileOf(SourceLocation location) const
    {
      return _sources.getFileEntryForID(_sources.getFileID(_sources.getExpansionLoc(location)));
    }

    // The file of the definition unless it is the file that uses it.
    FileEntry const* definingFileOf(Token const& name, MacroDefinition const& macro) const
    {
      auto const* info = macro.getMacroInfo();
      auto const* file = info != nullptr ? fileOf(info->getDefinitionLoc()) : nullptr;
      return file != fileOf(name.getLocation()) ? file : nullptr;
    }

    void recordUse(Token const& name, MacroDefinition const& macro)
    {
      if (_sources.isInMainFile(_sources.getExpansionLoc(name.getLocation())))
      {
        if (auto const* definingFile = definingFileOf(name, macro); definingFile != nullptr)
        {
          _graph.addNeed(fileOf(name.getLocation()), definingFile);
        }
      }
    }

    // Without the macro, another header can silently declare something else. A macro that is undefined later is a
    // parameter of the file that tests it, and the includer defines it.
    void recordCondition(Token const& name, MacroDefinition const& macro)
    {
      recordUse(name, macro);

      if (auto const* definingFile = definingFileOf(name, macro);
          definingFile != nullptr && !_sources.isInSystemHeader(macro.getMacroInfo()->getDefinitionLoc()))
      {
        _graph._conditions[name.getIdentifierInfo()].push_back(
          {.user = fileOf(name.getLocation()), .providers = {definingFile}});
      }
    }

    SourceManager const& _sources;
    IncludeGraph& _graph;
  };

  void IncludeGraph::observe(SourceManager const& sources, Preprocessor& preprocessor)
  {
    preprocessor.addPPCallbacks(std::make_unique<Observer>(sources, *this));
  }

  void IncludeGraph::clear()
  {
    _includes.clear();
    _directIncludes.clear();
    _needs.clear();
    _conditions.clear();
  }

  void IncludeGraph::addNeed(FileEntry const* user, ArrayRef<FileEntry const*> providers)
  {
    _needs.push_back({.user = user, .providers = providers.vec()});
  }

  CharSourceRange IncludeGraph::directInclude(FileEntry const* provider) const
  {
    return _directIncludes.lookup(provider);
  }

  bool IncludeGraph::isNeeded(FileEntry const* mainFile, FileEntry const* provider) const
  {
    auto available = llvm::SmallPtrSet<FileEntry const*, 32>{};
    // The command line can include files, too.
    auto pending = SmallVector<FileEntry const*, 32>{mainFile, nullptr};

    while (!pending.empty())
    {
      auto const* next = pending.pop_back_val();

      if (next == provider || !available.insert(next).second)
      {
        continue;
      }

      if (auto const found = _includes.find(next); found != _includes.end())
      {
        pending.append(found->second.begin(), found->second.end());
      }
    }

    auto const isAvailable = [&](FileEntry const* file) { return available.contains(file); };
    auto const isMissing = [&](Need const& need)
    { return isAvailable(need.user) && llvm::none_of(need.providers, isAvailable); };
    return llvm::any_of(_needs, isMissing) ||
           llvm::any_of(_conditions, [&](auto const& entry) { return llvm::any_of(entry.second, isMissing); });
  }
} // namespace clang::tidy::aobus
