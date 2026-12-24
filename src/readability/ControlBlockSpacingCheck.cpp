// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ControlBlockSpacingCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/StmtCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Casting.h>

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    size_t tokenIndexAt(SourceLocation loc, std::vector<Token> const& tokens)
    {
      // Macro locations cannot identify a token in the raw file buffer.
      if (loc.isInvalid() || loc.isMacroID())
      {
        return tokens.size();
      }

      auto const it = llvm::lower_bound(
        tokens, loc, [](Token const& token, SourceLocation location) { return token.getLocation() < location; });
      return it != tokens.end() && it->getLocation() == loc ? static_cast<size_t>(it - tokens.begin()) : tokens.size();
    }

    // The condition may span lines. Clang ends DoStmt at ')', but the
    // gap starts after its semicolon. Keep the diagnostic on the brace.
    size_t doWhileSemicolonIndex(DoStmt const& loop, std::vector<Token> const& tokens)
    {
      auto const rParen = tokenIndexAt(loop.getRParenLoc(), tokens);

      if (rParen == tokens.size() || !tokens[rParen].is(tok::r_paren))
      {
        return tokens.size();
      }

      size_t index = rParen + 1;

      while (index < tokens.size() && tokens[index].is(tok::comment))
      {
        ++index;
      }

      return index < tokens.size() && tokens[index].is(tok::semi) ? index : tokens.size();
    }

    bool hasFollowingHandler(CXXCatchStmt const& handler, ASTContext& context)
    {
      for (auto const& parent : context.getParents(handler))
      {
        if (auto const* tryStmt = parent.get<CXXTryStmt>(); tryStmt != nullptr)
        {
          if (std::uint32_t const count = tryStmt->getNumHandlers();
              count > 0 && tryStmt->getHandler(count - 1) != &handler)
          {
            return true;
          }
        }
      }

      return false;
    }

    StringRef tokenGap(Token const& left, Token const& right, StringRef buffer, SourceManager const& sm)
    {
      std::uint32_t const leftEnd = sm.getFileOffset(left.getLocation()) + left.getLength();
      std::uint32_t const rightStart = sm.getFileOffset(right.getLocation());
      return buffer.substr(leftEnd, rightStart - leftEnd);
    }

    bool isCommentAtLineStart(std::uint32_t commentOffset, StringRef buffer)
    {
      auto const prefix = buffer.take_front(commentOffset).rtrim(" \t");
      return prefix.empty() || prefix.ends_with('\n') || prefix.ends_with('\r');
    }

    size_t checkLeadingComments(size_t tokenIndex,
                                std::vector<Token> const& tokens,
                                StringRef buffer,
                                SourceManager const& sm,
                                StringRef stmtName,
                                ClangTidyCheck& check)
    {
      size_t currentIndex = tokenIndex;

      while (currentIndex > 0 && tokens[currentIndex - 1].is(tok::comment))
      {
        auto const& previousToken = tokens[currentIndex - 1];

        if (auto const& currentToken = tokens[currentIndex];
            tokenGap(previousToken, currentToken, buffer, sm).count('\n') >= 2)
        {
          if (currentIndex == tokenIndex && isCommentAtLineStart(sm.getFileOffset(previousToken.getLocation()), buffer))
          {
            check.diag(currentToken.getLocation(), "comment should be directly above '%0' without a blank line")
              << stmtName;
          }

          break;
        }

        currentIndex--;
      }

      return currentIndex;
    }

    size_t skipSameLineTokens(size_t startIndex, std::vector<Token> const& tokens, SourceManager const& sm)
    {
      std::uint32_t const line = sm.getSpellingLineNumber(tokens[startIndex].getLocation());
      size_t index = startIndex + 1;

      while (index < tokens.size() && sm.getSpellingLineNumber(tokens[index].getLocation()) == line)
      {
        index++;
      }

      return index;
    }

    size_t skipLeadingComments(size_t nextIndex, std::vector<Token> const& tokens, SourceManager const& sm)
    {
      size_t codeIndex = nextIndex;

      while (codeIndex < tokens.size() && tokens[codeIndex].is(tok::comment))
      {
        codeIndex = skipSameLineTokens(codeIndex, tokens, sm);
      }

      return codeIndex;
    }

    // A continued directive can span several physical lines. Like Clang,
    // tolerate spaces and tabs between the backslash and the line ending.
    bool containsLogicalLineBreak(StringRef gap)
    {
      for (size_t newline = gap.find('\n'); newline != StringRef::npos; newline = gap.find('\n', newline + 1))
      {
        bool continued = false;

        for (size_t i = newline; i > 0;)
        {
          --i;

          if (gap[i] == '\\')
          {
            continued = true;
            break;
          }

          if (gap[i] != ' ' && gap[i] != '\t' && gap[i] != '\r')
          {
            break;
          }
        }

        if (!continued)
        {
          return true;
        }
      }

      return false;
    }

    // The raw lexer retains comments for spacing checks, but a leading
    // comment counts as whitespace when deciding whether '#' starts a line.
    size_t logicalLineStartIndex(size_t index,
                                 std::vector<Token> const& tokens,
                                 StringRef buffer,
                                 SourceManager const& sm)
    {
      size_t first = index;

      while (first > 0 && !containsLogicalLineBreak(tokenGap(tokens[first - 1], tokens[first], buffer, sm)))
      {
        --first;
      }

      while (first + 1 < tokens.size() && tokens[first].is(tok::comment) &&
             !containsLogicalLineBreak(tokenGap(tokens[first], tokens[first + 1], buffer, sm)))
      {
        ++first;
      }

      return first;
    }

    StringRef directiveKeywordOnLine(size_t index,
                                     std::vector<Token> const& tokens,
                                     StringRef buffer,
                                     SourceManager const& sm)
    {
      if (index >= tokens.size())
      {
        return StringRef{};
      }

      size_t const first = logicalLineStartIndex(index, tokens, buffer, sm);

      if (!tokens[first].is(tok::hash))
      {
        return StringRef{};
      }

      // Comments are preprocessor whitespace between '#' and the name.
      size_t name = first + 1;

      while (name < tokens.size() && tokens[name].is(tok::comment))
      {
        ++name;
      }

      if (name >= tokens.size() || !tokens[name].is(tok::raw_identifier))
      {
        return StringRef{};
      }

      // A name-like token on the next line, for example after a null '#'
      // directive, is not part of the directive.
      if (logicalLineStartIndex(name, tokens, buffer, sm) != first)
      {
        return StringRef{};
      }

      return tokens[name].getRawIdentifier();
    }

    // Conditional directives separate branches on either side of a control
    // block. Other directives, such as #define and #pragma, still need spacing.
    bool isConditionalCompilationDirective(StringRef directiveKeyword)
    {
      return directiveKeyword == "if" || directiveKeyword == "ifdef" || directiveKeyword == "ifndef" ||
             directiveKeyword == "elif" || directiveKeyword == "elifdef" || directiveKeyword == "elifndef" ||
             directiveKeyword == "else" || directiveKeyword == "endif";
    }
  } // namespace

  ControlBlockSpacingCheck::ControlBlockSpacingCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _testBlockMacros{utils::options::parseStringList(Options.get("TestBlockMacros", ""))}
  {
  }

  void ControlBlockSpacingCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "TestBlockMacros", utils::options::serializeStringList(_testBlockMacros));
  }

  void ControlBlockSpacingCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(ifStmt().bind("stmt"), this);
    finder->addMatcher(forStmt().bind("stmt"), this);
    finder->addMatcher(cxxForRangeStmt().bind("stmt"), this);
    finder->addMatcher(whileStmt().bind("stmt"), this);
    finder->addMatcher(doStmt().bind("stmt"), this);
    finder->addMatcher(switchStmt().bind("stmt"), this);
    finder->addMatcher(cxxTryStmt().bind("stmt"), this);
    finder->addMatcher(cxxCatchStmt().bind("stmt"), this);
    finder->addMatcher(compoundStmt().bind("stmt"), this);
  }

  std::vector<Token> const& ControlBlockSpacingCheck::getTokens(FileID fid,
                                                                SourceManager& sm,
                                                                LangOptions const& langOpts)
  {
    if (auto const it = _fileTokens.find(fid); it != _fileTokens.end())
    {
      return it->second;
    }

    StringRef const buffer = sm.getBufferData(fid);
    auto lex = Lexer{sm.getLocForStartOfFile(fid), langOpts, buffer.begin(), buffer.begin(), buffer.end()};
    lex.SetCommentRetentionState(true);

    auto tokens = std::vector<Token>{};
    auto tok = Token{};

    while (true)
    {
      lex.LexFromRawLexer(tok);
      tokens.push_back(tok);

      if (tok.is(tok::eof))
      {
        break;
      }
    }

    return _fileTokens[fid] = std::move(tokens);
  }

  void ControlBlockSpacingCheck::onEndOfTranslationUnit()
  {
    _fileTokens.clear();
    _processedFiles.clear();
  }

  void ControlBlockSpacingCheck::checkSpacingBefore(size_t tokenIndex,
                                                    std::vector<Token> const& tokens,
                                                    StringRef buffer,
                                                    SourceManager const& sm,
                                                    StringRef stmtName)
  {
    size_t const commentStartIndex = checkLeadingComments(tokenIndex, tokens, buffer, sm, stmtName, *this);

    if (commentStartIndex > 0)
    {
      size_t const codePrevIndex = commentStartIndex - 1;

      if (isConditionalCompilationDirective(directiveKeywordOnLine(codePrevIndex, tokens, buffer, sm)))
      {
        return;
      }

      auto const& previousCodeToken = tokens[codePrevIndex];
      auto const& nextToken = tokens[commentStartIndex];
      bool const isBlockStart = previousCodeToken.is(tok::l_brace) || previousCodeToken.is(tok::colon);

      // A leading comment provides visual separation only if it starts on
      // its own line. Measure the gap before the comment, not after it.
      size_t const newlinesMin = (commentStartIndex < tokenIndex) ? 1 : 2;

      bool const isChainAfterBrace = (stmtName == "catch" || stmtName == "try") && previousCodeToken.is(tok::r_brace);

      if (!isBlockStart && !isChainAfterBrace &&
          tokenGap(previousCodeToken, nextToken, buffer, sm).count('\n') < newlinesMin)
      {
        diag(nextToken.getLocation(), "expected a blank line before '%0'") << stmtName;
      }
    }
  }

  void ControlBlockSpacingCheck::checkControlStatement(SourceLocation loc,
                                                       SourceManager& sm,
                                                       ASTContext& context,
                                                       StringRef stmtName)
  {
    FileID const fid = sm.getFileID(loc);
    auto const& tokens = getTokens(fid, sm, context.getLangOpts());

    if (auto const index = tokenIndexAt(loc, tokens); index < tokens.size())
    {
      checkSpacingBefore(index, tokens, sm.getBufferData(fid), sm, stmtName);
    }
  }

  void ControlBlockSpacingCheck::checkBlockStart(SourceLocation loc, SourceManager& sm, ASTContext& context)
  {
    FileID const fid = sm.getFileID(loc);
    auto const& tokens = getTokens(fid, sm, context.getLangOpts());

    if (auto const index = tokenIndexAt(loc, tokens); index + 1 < tokens.size())
    {
      auto const& nextToken = tokens[index + 1];
      StringRef const gap = tokenGap(tokens[index], nextToken, sm.getBufferData(fid), sm);

      if (gap.count('\n') >= 2)
      {
        diag(nextToken.getLocation(), "do not put blank lines at the start of a block");
      }
    }
  }

  void ControlBlockSpacingCheck::checkBlockEnd(CompoundStmt const* block, SourceManager& sm, ASTContext& context)
  {
    auto const loc = block->getRBracLoc();
    FileID const fid = sm.getFileID(loc);
    auto const& tokens = getTokens(fid, sm, context.getLangOpts());
    auto const index = tokenIndexAt(loc, tokens);

    if (index == tokens.size())
    {
      return;
    }

    if (index > 0)
    {
      StringRef const gap = tokenGap(tokens[index - 1], tokens[index], sm.getBufferData(fid), sm);

      if (gap.count('\n') >= 2)
      {
        diag(loc, "do not put blank lines at the end of a block");
      }
    }

    handleControlBody(block, context, index, tokens);
  }

  void ControlBlockSpacingCheck::checkFileOnce(FileID fid, SourceManager& sm, ASTContext& context)
  {
    if (_testBlockMacros.empty() || !_processedFiles.insert(fid).second)
    {
      return;
    }

    auto const& tokens = getTokens(fid, sm, context.getLangOpts());
    StringRef const buffer = sm.getBufferData(fid);

    for (size_t i = 1; i < tokens.size(); ++i)
    {
      if (tokens[i].is(tok::raw_identifier))
      {
        if (StringRef const name = tokens[i].getRawIdentifier(); llvm::is_contained(_testBlockMacros, name))
        {
          checkSpacingBefore(i, tokens, buffer, sm, name);
        }
      }
    }
  }

  void ControlBlockSpacingCheck::checkSpacingAfterBlock(size_t rBraceIndex,
                                                        size_t endIndex,
                                                        std::vector<Token> const& tokens,
                                                        SourceManager const& sm)
  {
    auto const rBraceLoc = tokens[rBraceIndex].getLocation();
    StringRef const buffer = sm.getBufferData(sm.getFileID(rBraceLoc));
    size_t const nextIndex = skipSameLineTokens(endIndex, tokens, sm);
    size_t const codeIndex = skipLeadingComments(nextIndex, tokens, sm);

    if (codeIndex >= tokens.size() || tokens[codeIndex].is(tok::r_brace))
    {
      return;
    }

    if (isConditionalCompilationDirective(directiveKeywordOnLine(codeIndex, tokens, buffer, sm)))
    {
      return;
    }

    StringRef const gap = tokenGap(tokens[endIndex], tokens[codeIndex], buffer, sm);

    if (size_t const newlines = gap.count('\n'); newlines < 2)
    {
      if (newlines >= 1 && codeIndex > nextIndex && tokens[codeIndex - 1].is(tok::comment))
      {
        return;
      }

      diag(rBraceLoc, "expected a blank line after closing '}' of control block");
    }
  }

  void ControlBlockSpacingCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* stmt = result.Nodes.getNodeAs<Stmt>("stmt");

    if (auto const* block = llvm::dyn_cast<CompoundStmt>(stmt); block != nullptr)
    {
      handleCompoundBlock(block, *result.SourceManager, result);
    }
    else
    {
      handleControlStatement(stmt, *result.SourceManager, result);
    }
  }

  void ControlBlockSpacingCheck::handleControlStatement(Stmt const* ctrl,
                                                        SourceManager& sm,
                                                        MatchFinder::MatchResult const& result)
  {
    SourceLocation const loc = ctrl->getBeginLoc();

    if (loc.isInvalid() || loc.isMacroID() || sm.isInSystemHeader(loc))
    {
      return;
    }

    auto stmtName = StringRef{"control statement"};

    if (llvm::isa<IfStmt>(ctrl))
    {
      if (llvm::any_of(result.Context->getParents(*ctrl),
                       [](DynTypedNode const& parent) { return parent.get<IfStmt>() != nullptr; }))
      {
        return;
      }

      stmtName = "if";
    }
    else if (llvm::isa<ForStmt>(ctrl) || llvm::isa<CXXForRangeStmt>(ctrl))
    {
      stmtName = "for";
    }
    else if (llvm::isa<WhileStmt>(ctrl))
    {
      stmtName = "while";
    }
    else if (llvm::isa<DoStmt>(ctrl))
    {
      stmtName = "do";
    }
    else if (llvm::isa<SwitchStmt>(ctrl))
    {
      stmtName = "switch";
    }
    else if (llvm::isa<CXXTryStmt>(ctrl))
    {
      stmtName = "try";
    }
    else if (llvm::isa<CXXCatchStmt>(ctrl))
    {
      stmtName = "catch";
    }

    checkControlStatement(loc, sm, *result.Context, stmtName);
    checkFileOnce(sm.getFileID(loc), sm, *result.Context);
  }

  void ControlBlockSpacingCheck::handleCompoundBlock(CompoundStmt const* block,
                                                     SourceManager& sm,
                                                     MatchFinder::MatchResult const& result)
  {
    SourceLocation const lBraceLoc = block->getLBracLoc();
    SourceLocation const rBraceLoc = block->getRBracLoc();

    if (!lBraceLoc.isInvalid() && !lBraceLoc.isMacroID() && !sm.isInSystemHeader(lBraceLoc))
    {
      checkBlockStart(lBraceLoc, sm, *result.Context);
      checkFileOnce(sm.getFileID(lBraceLoc), sm, *result.Context);
    }

    if (!rBraceLoc.isInvalid() && !rBraceLoc.isMacroID() && !sm.isInSystemHeader(rBraceLoc))
    {
      checkBlockEnd(block, sm, *result.Context);
    }
  }

  void ControlBlockSpacingCheck::handleControlBody(CompoundStmt const* ctrlBody,
                                                   ASTContext& context,
                                                   size_t index,
                                                   std::vector<Token> const& tokens)
  {
    // Shared template nodes can have multiple parents. Only the final branch
    // of an if/else or try/catch chain needs spacing after its closing brace.
    bool isControlBody = false;
    size_t endIndex = index;

    for (auto const& parent : context.getParents(*ctrlBody))
    {
      if (auto const* parentIf = parent.get<IfStmt>(); parentIf != nullptr)
      {
        if (parentIf->getThen() == ctrlBody && parentIf->getElse() != nullptr)
        {
          return;
        }

        isControlBody = true;
      }
      else if (auto const* parentTry = parent.get<CXXTryStmt>(); parentTry != nullptr)
      {
        if (parentTry->getTryBlock() == ctrlBody && parentTry->getNumHandlers() > 0)
        {
          return;
        }

        isControlBody = true;
      }
      else if (auto const* parentCatch = parent.get<CXXCatchStmt>(); parentCatch != nullptr)
      {
        if (hasFollowingHandler(*parentCatch, context))
        {
          return;
        }

        isControlBody = true;
      }
      else if (auto const* loop = parent.get<DoStmt>(); loop != nullptr)
      {
        endIndex = doWhileSemicolonIndex(*loop, tokens);

        if (endIndex == tokens.size())
        {
          return;
        }

        isControlBody = true;
      }
      else if (auto const* stmt = parent.get<Stmt>();
               stmt != nullptr && llvm::isa<ForStmt, CXXForRangeStmt, WhileStmt, SwitchStmt>(stmt))
      {
        isControlBody = true;
      }
    }

    if (isControlBody)
    {
      checkSpacingAfterBlock(index, endIndex, tokens, context.getSourceManager());
    }
  }
} // namespace clang::tidy::aobus
