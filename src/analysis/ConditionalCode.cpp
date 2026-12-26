// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Aobus Contributors

#include "ConditionalCode.h"

#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/MacroInfo.h>
#include <clang/Lex/PPCallbacks.h>
#include <clang/Lex/Preprocessor.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

namespace clang::tidy::aobus
{
  class ConditionalCode::Recorder final : public PPCallbacks
  {
  public:
    explicit Recorder(ConditionalCode& code)
      : _code{code}
    {
    }

    void If(SourceLocation loc, SourceRange /*condition*/, ConditionValueKind /*value*/) override { addDirective(loc); }

    void Elif(SourceLocation loc,
              SourceRange /*condition*/,
              ConditionValueKind /*value*/,
              SourceLocation /*ifLoc*/) override
    {
      addDirective(loc);
    }

    void Ifdef(SourceLocation loc, Token const& /*name*/, MacroDefinition const& /*definition*/) override
    {
      addDirective(loc);
    }

    void Ifndef(SourceLocation loc, Token const& /*name*/, MacroDefinition const& /*definition*/) override
    {
      addDirective(loc);
    }

    void Else(SourceLocation loc, SourceLocation /*ifLoc*/) override { addDirective(loc); }
    void Endif(SourceLocation loc, SourceLocation /*ifLoc*/) override { addDirective(loc); }

    void SourceRangeSkipped(SourceRange range, SourceLocation /*endifLoc*/) override
    {
      addDirective(range.getBegin());
      addHiddenRange(range);
    }

    void MacroExpands(Token const& /*name*/,
                      MacroDefinition const& /*definition*/,
                      SourceRange range,
                      MacroArgs const* arguments) override
    {
      if (arguments != nullptr)
      {
        // An object-like alias can supply the macro name while its arguments are written at the call site.
        addHiddenRange(_code._sourceManager->getExpansionRange(range).getAsRange());
      }
    }

  private:
    void addDirective(SourceLocation loc)
    {
      if (loc.isValid() && loc.isFileID())
      {
        auto const [fid, offset] = _code._sourceManager->getDecomposedLoc(loc);
        _code._files[fid].directives.push_back(offset);
      }
    }

    void addHiddenRange(SourceRange range)
    {
      if (range.isValid() && _code._sourceManager->isWrittenInSameFile(range.getBegin(), range.getEnd()))
      {
        _code._files[_code._sourceManager->getFileID(range.getBegin())].hiddenRanges.push_back(range);
      }
    }

    ConditionalCode& _code;
  };

  void ConditionalCode::attach(Preprocessor& pp)
  {
    _files.clear();
    _sourceManager = &pp.getSourceManager();
    _langOptions = pp.getLangOpts();
    pp.addPPCallbacks(std::make_unique<Recorder>(*this));
  }

  namespace
  {
    bool containsBetween(std::vector<std::uint32_t> const& offsets, std::uint32_t first, std::uint32_t last)
    {
      auto const next = llvm::upper_bound(offsets, first);
      return next != offsets.end() && *next < last;
    }
  } // namespace

  bool ConditionalCode::isDividedBetween(SourceLocation begin, SourceLocation end)
  {
    auto const [fid, first] = _sourceManager->getDecomposedLoc(_sourceManager->getFileLoc(begin));
    auto const last = _sourceManager->getFileOffset(_sourceManager->getFileLoc(end));
    auto const file = _files.find(fid);

    if (file == _files.end())
    {
      return false;
    }

    index(file->second);
    return containsBetween(file->second.directives, first, last);
  }

  bool ConditionalCode::canMention(llvm::StringRef name, SourceLocation begin, SourceLocation end)
  {
    auto const [fid, first] = _sourceManager->getDecomposedLoc(_sourceManager->getFileLoc(begin));
    auto const last = _sourceManager->getFileOffset(_sourceManager->getFileLoc(end));
    auto const file = _files.find(fid);

    if (file == _files.end())
    {
      return false;
    }

    index(file->second);
    auto const offsets = file->second.identifiers.find(name);
    return offsets != file->second.identifiers.end() && containsBetween(offsets->second, first, last);
  }

  void ConditionalCode::index(File& file) const
  {
    if (file.isIndexed)
    {
      return;
    }

    file.isIndexed = true;
    llvm::sort(file.directives);
    // A nested macro call is part of the outer one.
    std::uint32_t indexedEnd = 0;
    llvm::sort(
      file.hiddenRanges,
      [](SourceRange lhs, SourceRange rhs)
      { return lhs.getBegin() != rhs.getBegin() ? lhs.getBegin() < rhs.getBegin() : rhs.getEnd() < lhs.getEnd(); });

    for (auto const range : file.hiddenRanges)
    {
      auto const [fid, begin] = _sourceManager->getDecomposedLoc(range.getBegin());
      auto const end = _sourceManager->getFileOffset(range.getEnd());

      if (end < indexedEnd)
      {
        continue;
      }

      auto const buffer = _sourceManager->getBufferData(fid);
      auto lexer = Lexer{_sourceManager->getLocForStartOfFile(fid),
                         _langOptions,
                         buffer.begin(),
                         buffer.begin() + std::max(begin, indexedEnd),
                         buffer.end()};
      indexedEnd = end;

      for (auto token = Token{}; !lexer.LexFromRawLexer(token);)
      {
        auto const offset = _sourceManager->getFileOffset(token.getLocation());

        if (offset > end)
        {
          break;
        }

        if (token.is(tok::raw_identifier))
        {
          file.identifiers[token.getRawIdentifier()].push_back(offset);
        }
      }
    }
  }
} // namespace clang::tidy::aobus
