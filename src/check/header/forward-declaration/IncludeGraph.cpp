// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "IncludeGraph.h"

#include <clang/Basic/FileEntry.h>
#include <clang/Basic/IdentifierTable.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Lex/MacroArgs.h>
#include <clang/Lex/MacroInfo.h>
#include <clang/Lex/PPCallbacks.h>
#include <clang/Lex/Preprocessor.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>

#include <cstddef>
#include <memory>

namespace clang::tidy::aobus
{
  class IncludeGraph::Observer final : public PPCallbacks
  {
  public:
    Observer(SourceManager const& sources, IncludeGraph& graph)
      : _sources{sources}, _graph{graph}
    {
    }

    void InclusionDirective(SourceLocation hash,
                            Token const& /*token*/,
                            StringRef /*name*/,
                            bool /*isAngled*/,
                            CharSourceRange /*range*/,
                            OptionalFileEntryRef file,
                            StringRef /*searchPath*/,
                            StringRef /*relativePath*/,
                            Module const* /*suggestedModule*/,
                            bool /*wasModuleImported*/,
                            SrcMgr::CharacteristicKind /*kind*/) override
    {
      if (file)
      {
        _graph._includes[fileOf(hash)].insert(&file->getFileEntry());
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
    _needs.clear();
    _conditions.clear();
  }

  void IncludeGraph::addNeed(FileEntry const* user, ArrayRef<FileEntry const*> providers)
  {
    _needs.push_back({.user = user, .providers = providers.vec()});
  }

  bool IncludeGraph::hasInclude(FileEntry const* includer, FileEntry const* file) const
  {
    auto const found = _includes.find(includer);
    return found != _includes.end() && found->second.contains(file);
  }

  IncludeGraph::FileSet IncludeGraph::findIncluded(FileEntry const* file, ArrayRef<FileEntry const*> omitted) const
  {
    auto files = FileSet{};
    auto pending = SmallVector<FileEntry const*, 32>{file};

    while (!pending.empty())
    {
      auto const* next = pending.pop_back_val();

      if (llvm::is_contained(omitted, next) || !files.insert(next).second)
      {
        continue;
      }

      if (auto const found = _includes.find(next); found != _includes.end())
      {
        pending.append(found->second.begin(), found->second.end());
      }
    }

    return files;
  }

  void IncludeGraph::removeNeeded(FileEntry const* mainFile, SmallVectorImpl<FileEntry const*>& files) const
  {
    auto needs = _needs;

    for (auto const& [macro, conditions] : _conditions)
    {
      llvm::append_range(needs, conditions);
    }

    auto supplied = llvm::DenseMap<FileEntry const*, FileSet>{};

    for (auto const* file : files)
    {
      supplied.try_emplace(file, findIncluded(file, {}));
    }

    while (!files.empty())
    {
      auto available = findIncluded(mainFile, files);
      // The command line can include files, too.
      available.insert_range(findIncluded(nullptr, files));

      // A need that only one file can meet decides first. Another need might then have a provider.
      auto const* needed = files.end();
      auto fewest = files.size() + 1;

      for (auto const& [user, providers] : needs)
      {
        auto const isAvailable = [&](FileEntry const* provider) { return available.contains(provider); };

        if (!isAvailable(user) || llvm::any_of(providers, isAvailable))
        {
          continue;
        }

        auto const canMeet = [&](FileEntry const* file)
        {
          auto const& all = supplied.find(file)->second;
          return llvm::any_of(providers, [&](FileEntry const* provider) { return all.contains(provider); });
        };

        if (auto const count = static_cast<std::size_t>(llvm::count_if(files, canMeet)); count != 0)
        {
          if (auto const* first = llvm::find_if(files, canMeet); count < fewest || (count == fewest && first < needed))
          {
            needed = first;
            fewest = count;
          }
        }
      }

      if (needed == files.end())
      {
        return;
      }

      files.erase(needed);
    }
  }
} // namespace clang::tidy::aobus
