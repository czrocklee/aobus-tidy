// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ControlBlockSpacingCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/StmtCXX.h>
#include <clang/AST/StmtOpenMP.h>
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
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Casting.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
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

    Stmt const* withAttributes(Stmt const* stmt, ASTContext& context)
    {
      for (auto const& parent : context.getParents(*stmt))
      {
        if (auto const* attributed = parent.get<AttributedStmt>(); attributed != nullptr)
        {
          return attributed;
        }
      }

      return stmt;
    }

    // The statement with its labels, attributes and OpenMP directives, as the parent contains it.
    Stmt const* withWrappers(Stmt const* stmt, ASTContext& context)
    {
      auto node = DynTypedNode::create(*stmt);

      while (true)
      {
        auto const parents = context.getParents(node);

        if (parents.empty())
        {
          return stmt;
        }

        node = parents[0];

        if (auto const* wrapper = node.get<Stmt>(); isa_and_nonnull<AttributedStmt,
                                                                    LabelStmt,
                                                                    SwitchCase,
                                                                    CapturedStmt,
                                                                    OMPExecutableDirective,
                                                                    OMPCanonicalLoop>(wrapper))
        {
          stmt = wrapper;
        }
        else if (node.get<CapturedDecl>() == nullptr)
        {
          return stmt;
        }
      }
    }

    bool isControlParent(DynTypedNode const& parent)
    {
      auto const* stmt = parent.get<Stmt>();
      return stmt != nullptr &&
             llvm::isa<IfStmt, ForStmt, CXXForRangeStmt, WhileStmt, DoStmt, SwitchStmt, CXXTryStmt, CXXCatchStmt>(stmt);
    }

    bool hasFollowingBranch(Stmt const& control, Stmt const* body)
    {
      if (auto const* branch = llvm::dyn_cast<IfStmt>(&control); branch != nullptr)
      {
        return branch->getThen() == body && branch->getElse() != nullptr;
      }

      auto const* attempt = llvm::dyn_cast<CXXTryStmt>(&control);
      return attempt != nullptr && attempt->getNumHandlers() != 0 &&
             attempt->getHandler(attempt->getNumHandlers() - 1) != body;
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

    // Whether the comment follows code on its line.
    bool isTrailingComment(size_t index, std::vector<Token> const& tokens, StringRef buffer, SourceManager const& sm)
    {
      while (!isCommentAtLineStart(sm.getFileOffset(tokens[index].getLocation()), buffer))
      {
        --index;

        if (!tokens[index].is(tok::comment))
        {
          return true;
        }
      }

      return false;
    }

    size_t checkLeadingComments(size_t tokenIndex,
                                std::vector<Token> const& tokens,
                                StringRef buffer,
                                SourceManager const& sm,
                                StringRef stmtName,
                                ClangTidyCheck& check)
    {
      size_t currentIndex = tokenIndex;

      while (currentIndex > 0 && tokens[currentIndex - 1].is(tok::comment) &&
             !isTrailingComment(currentIndex - 1, tokens, buffer, sm))
      {
        auto const& previousToken = tokens[currentIndex - 1];

        if (auto const& currentToken = tokens[currentIndex];
            tokenGap(previousToken, currentToken, buffer, sm).count('\n') >= 2)
        {
          if (currentIndex == tokenIndex)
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
      auto const [fid, offset] = sm.getDecomposedLoc(tokens[startIndex].getLocation());
      std::uint32_t const line = sm.getLineNumber(fid, offset);
      // Search instead of walking: a generated file can have thousands of blocks on one line.
      auto const rest = llvm::drop_begin(tokens, startIndex + 1);
      auto const next = llvm::partition_point(
        rest, [&](Token const& token) { return sm.getLineNumber(fid, sm.getFileOffset(token.getLocation())) == line; });
      return static_cast<size_t>(next - tokens.begin());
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

    StringRef directiveKeywordAt(size_t index, ControlBlockSpacingCheck::FileTokens const& file)
    {
      auto const next = llvm::partition_point(file.directives,
                                              [index](ControlBlockSpacingCheck::Directive const& directive)
                                              { return directive.end <= index; });
      return next != file.directives.end() && next->begin <= index ? next->keyword : StringRef{};
    }

    // The raw lexer retains comments for spacing checks, but a leading
    // comment counts as whitespace when deciding whether '#' starts a line.
    std::vector<ControlBlockSpacingCheck::Directive> findDirectives(std::vector<Token> const& tokens,
                                                                    StringRef buffer,
                                                                    SourceManager const& sm)
    {
      auto result = std::vector<ControlBlockSpacingCheck::Directive>{};
      auto const isComment = [](Token const& token) { return token.is(tok::comment); };

      for (size_t begin = 0; begin < tokens.size();)
      {
        size_t end = begin + 1;

        while (end < tokens.size() && !containsLogicalLineBreak(tokenGap(tokens[end - 1], tokens[end], buffer, sm)))
        {
          ++end;
        }

        auto const line = llvm::ArrayRef<Token>{tokens}.slice(begin, end - begin);

        if (auto const* hash = llvm::find_if_not(line, isComment); hash != line.end() && hash->is(tok::hash))
        {
          // Comments are preprocessor whitespace between '#' and the name.
          auto const* name = std::find_if_not(std::next(hash), line.end(), isComment);
          result.push_back({
            .begin = begin + static_cast<size_t>(hash - line.begin()),
            .end = end,
            .keyword = name != line.end() && name->is(tok::raw_identifier) ? name->getRawIdentifier() : StringRef{},
          });
        }

        begin = end;
      }

      return result;
    }

    // A pragma such as "pack(pop)" ends what precedes it.
    bool isEndOfRegion(ControlBlockSpacingCheck::Directive const& directive, std::vector<Token> const& tokens)
    {
      return llvm::any_of(llvm::ArrayRef<Token>{tokens}.slice(directive.begin, directive.end - directive.begin),
                          [](Token const& token)
                          {
                            return token.is(tok::raw_identifier) &&
                                   llvm::is_contained(
                                     {"pop", "pop_macro", "end", "endregion"}, token.getRawIdentifier());
                          });
    }

    // A pragma applies to the statement directly below it. Return the start of that group.
    size_t skipAttachedPragmas(size_t tokenIndex,
                               ControlBlockSpacingCheck::FileTokens const& file,
                               StringRef buffer,
                               SourceManager const& sm)
    {
      size_t first = tokenIndex;

      for (size_t index = tokenIndex;;)
      {
        auto const next = llvm::partition_point(file.directives,
                                                [index](ControlBlockSpacingCheck::Directive const& directive)
                                                { return directive.end <= index; });

        if (next != file.directives.end() && next->begin <= index && next->keyword == "pragma")
        {
          if (isEndOfRegion(*next, file.tokens))
          {
            return first;
          }

          first = next->begin;
        }

        index = first;

        // Comments can be in between, but no blank line.
        while (true)
        {
          if (index == 0 || tokenGap(file.tokens[index - 1], file.tokens[index], buffer, sm).count('\n') >= 2)
          {
            return first;
          }

          --index;

          if (!file.tokens[index].is(tok::comment) || !directiveKeywordAt(index, file).empty())
          {
            break;
          }
        }

        if (directiveKeywordAt(index, file) != "pragma")
        {
          return first;
        }
      }
    }

    // A loop hint starts inside its pragma. Return the first token of the loop itself.
    size_t skipOwnPragmas(size_t tokenIndex, ControlBlockSpacingCheck::FileTokens const& file)
    {
      auto next = llvm::partition_point(file.directives,
                                        [tokenIndex](ControlBlockSpacingCheck::Directive const& directive)
                                        { return directive.end <= tokenIndex; });

      for (; next != file.directives.end() && next->begin <= tokenIndex; ++next)
      {
        tokenIndex = next->end;

        while (tokenIndex < file.tokens.size() && file.tokens[tokenIndex].is(tok::comment))
        {
          ++tokenIndex;
        }
      }

      return tokenIndex;
    }

    // A line such as `[] { while (next()) {} }` has no room for blank lines.
    bool isInOneLineBlock(Stmt const& control, ASTContext& context)
    {
      auto const& sm = context.getSourceManager();
      auto node = DynTypedNode::create(control);

      while (true)
      {
        auto const parents = context.getParents(node);

        if (parents.empty())
        {
          return false;
        }

        node = parents[0];

        if (auto const* block = node.get<CompoundStmt>(); block != nullptr)
        {
          return block->getLBracLoc().isFileID() && block->getRBracLoc().isFileID() &&
                 sm.getSpellingLineNumber(block->getLBracLoc()) == sm.getSpellingLineNumber(block->getRBracLoc());
        }

        if (node.get<Stmt>() == nullptr)
        {
          return false;
        }
      }
    }

    // A function-try-block is the body of a function, not a statement in one.
    bool isFunctionBody(Stmt const& control, ASTContext& context)
    {
      return isa<CXXTryStmt>(control) &&
             llvm::any_of(context.getParents(control),
                          [](DynTypedNode const& parent) { return parent.get<FunctionDecl>() != nullptr; });
    }

    // Whether the identifier can start a statement such as SECTION("name") { ... }. Otherwise, it is an ordinary name.
    bool isBlockMacro(size_t index, ControlBlockSpacingCheck::FileTokens const& file)
    {
      auto const isComment = [](Token const& token) { return token.is(tok::comment); };
      auto const tokens = llvm::ArrayRef<Token>{file.tokens};
      auto const* const next = llvm::find_if_not(tokens.drop_front(index + 1), isComment);

      if (!directiveKeywordAt(index, file).empty() || next == tokens.end() ||
          !next->isOneOf(tok::l_paren, tok::l_brace))
      {
        return false;
      }

      auto const before = llvm::reverse(tokens.take_front(index));
      auto const previous = llvm::find_if_not(before, isComment);
      return previous == before.end() ||
             previous->isOneOf(tok::semi, tok::l_brace, tok::r_brace, tok::colon, tok::r_paren) ||
             !directiveKeywordAt(static_cast<size_t>(&*previous - tokens.begin()), file).empty();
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

  ControlBlockSpacingCheck::FileTokens const& ControlBlockSpacingCheck::getTokens(FileID fid,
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

    auto directives = findDirectives(tokens, buffer, sm);
    return _fileTokens[fid] = {.tokens = std::move(tokens), .directives = std::move(directives)};
  }

  void ControlBlockSpacingCheck::onEndOfTranslationUnit()
  {
    _fileTokens.clear();
    _processedFiles.clear();
  }

  void ControlBlockSpacingCheck::checkSpacingBefore(size_t tokenIndex,
                                                    FileTokens const& file,
                                                    StringRef buffer,
                                                    SourceManager const& sm,
                                                    StringRef stmtName)
  {
    auto const& tokens = file.tokens;
    size_t const firstIndex = skipAttachedPragmas(tokenIndex, file, buffer, sm);
    size_t const commentStartIndex = checkLeadingComments(firstIndex, tokens, buffer, sm, stmtName, *this);

    if (commentStartIndex > 0)
    {
      size_t codePrevIndex = commentStartIndex - 1;

      if (isConditionalCompilationDirective(directiveKeywordAt(codePrevIndex, file)))
      {
        return;
      }

      auto const& previousToken = tokens[codePrevIndex];

      while (codePrevIndex > 0 && tokens[codePrevIndex].is(tok::comment))
      {
        --codePrevIndex;
      }

      auto const& previousCodeToken = tokens[codePrevIndex];
      auto const& nextToken = tokens[commentStartIndex];
      bool const isBlockStart = previousCodeToken.is(tok::l_brace) || previousCodeToken.is(tok::colon);

      // A leading comment provides visual separation only if it starts on
      // its own line. Measure the gap before the comment, not after it.
      size_t const newlinesMin = (commentStartIndex < firstIndex) ? 1 : 2;

      bool const isChainAfterBrace = stmtName == "catch" && previousCodeToken.is(tok::r_brace);

      if (!isBlockStart && !isChainAfterBrace &&
          tokenGap(previousToken, nextToken, buffer, sm).count('\n') < newlinesMin)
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
    auto const& file = getTokens(fid, sm, context.getLangOpts());

    if (auto const index = skipOwnPragmas(tokenIndexAt(loc, file.tokens), file); index < file.tokens.size())
    {
      checkSpacingBefore(index, file, sm.getBufferData(fid), sm, stmtName);
    }
  }

  void ControlBlockSpacingCheck::checkBlockStart(SourceLocation loc, SourceManager& sm, ASTContext& context)
  {
    FileID const fid = sm.getFileID(loc);
    auto const& tokens = getTokens(fid, sm, context.getLangOpts()).tokens;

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
    auto const& file = getTokens(fid, sm, context.getLangOpts());
    auto const& tokens = file.tokens;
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

    handleControlBody(block, context, index, file);
  }

  void ControlBlockSpacingCheck::checkFileOnce(FileID fid, SourceManager& sm, ASTContext& context)
  {
    if (_testBlockMacros.empty() || !_processedFiles.insert(fid).second)
    {
      return;
    }

    auto const& file = getTokens(fid, sm, context.getLangOpts());
    auto const& tokens = file.tokens;
    StringRef const buffer = sm.getBufferData(fid);

    for (size_t i = 1; i < tokens.size(); ++i)
    {
      if (tokens[i].is(tok::raw_identifier) && llvm::is_contained(_testBlockMacros, tokens[i].getRawIdentifier()) &&
          isBlockMacro(i, file))
      {
        checkSpacingBefore(i, file, buffer, sm, tokens[i].getRawIdentifier());
      }
    }
  }

  void ControlBlockSpacingCheck::checkSpacingAfterBlock(size_t rBraceIndex,
                                                        size_t endIndex,
                                                        FileTokens const& file,
                                                        SourceManager const& sm)
  {
    auto const& tokens = file.tokens;
    auto const rBraceLoc = tokens[rBraceIndex].getLocation();
    StringRef const buffer = sm.getBufferData(sm.getFileID(rBraceLoc));
    size_t const nextIndex = skipSameLineTokens(endIndex, tokens, sm);
    size_t const codeIndex = skipLeadingComments(nextIndex, tokens, sm);

    if (codeIndex >= tokens.size() || tokens[codeIndex].isOneOf(tok::r_brace, tok::eof))
    {
      return;
    }

    if (isConditionalCompilationDirective(directiveKeywordAt(codeIndex, file)))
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
    auto const* statement = withAttributes(ctrl, *result.Context);
    SourceLocation const loc = statement->getBeginLoc();

    if (loc.isInvalid() || loc.isMacroID() || sm.isInSystemHeader(loc))
    {
      return;
    }

    if ((!llvm::isa<CXXCatchStmt>(ctrl) &&
         llvm::any_of(result.Context->getParents(*withWrappers(ctrl, *result.Context)), isControlParent)) ||
        isFunctionBody(*ctrl, *result.Context) || isInOneLineBlock(*statement, *result.Context))
    {
      return;
    }

    auto stmtName = StringRef{"control statement"};

    if (llvm::isa<IfStmt>(ctrl))
    {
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
                                                   FileTokens const& file)
  {
    // An unbraced outer statement can attach an else or a do-while tail
    // to this closing brace. Shared template statements can have multiple parents.
    auto pending = llvm::SmallVector<Stmt const*, 4>{ctrlBody};
    bool isControlBody = false;
    size_t endIndex = index;

    while (!pending.empty())
    {
      auto const* body = withWrappers(pending.pop_back_val(), context);

      for (auto const& parent : context.getParents(*body))
      {
        if (!isControlParent(parent))
        {
          continue;
        }

        auto const* control = parent.get<Stmt>();

        if (hasFollowingBranch(*control, body) || isFunctionBody(*control, context))
        {
          return;
        }

        if (auto const* loop = llvm::dyn_cast<DoStmt>(control); loop != nullptr)
        {
          endIndex = doWhileSemicolonIndex(*loop, file.tokens);

          if (endIndex == file.tokens.size())
          {
            return;
          }
        }

        isControlBody = true;
        pending.push_back(control);
      }
    }

    if (isControlBody && !isInOneLineBlock(*ctrlBody, context))
    {
      checkSpacingAfterBlock(index, endIndex, file, context.getSourceManager());
    }
  }
} // namespace clang::tidy::aobus
