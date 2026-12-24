// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Stmt.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/DenseSet.h>

#include <cstddef>
#include <vector>

namespace clang::tidy::aobus
{
  class ControlBlockSpacingCheck : public ClangTidyCheck
  {
  public:
    ControlBlockSpacingCheck(StringRef name, ClangTidyContext* context);
    void storeOptions(ClangTidyOptions::OptionMap& options) override;

    void registerMatchers(ast_matchers::MatchFinder* finder) override;
    void check(ast_matchers::MatchFinder::MatchResult const& result) override;
    void onEndOfTranslationUnit() override;

  private:
    std::vector<Token> const& getTokens(FileID fid, SourceManager& sm, LangOptions const& langOpts);
    void checkFileOnce(FileID fid, SourceManager& sm, ASTContext& context);
    void checkSpacingBefore(size_t tokenIndex,
                            std::vector<Token> const& tokens,
                            StringRef buffer,
                            SourceManager const& sm,
                            StringRef stmtName);
    void checkControlStatement(SourceLocation loc, SourceManager& sm, ASTContext& context, StringRef stmtName);
    void checkBlockStart(SourceLocation loc, SourceManager& sm, ASTContext& context);
    void checkBlockEnd(CompoundStmt const* block, SourceManager& sm, ASTContext& context);
    void checkSpacingAfterBlock(size_t rBraceIndex,
                                size_t endIndex,
                                std::vector<Token> const& tokens,
                                SourceManager const& sm);

    void handleControlStatement(Stmt const* ctrl,
                                SourceManager& sm,
                                ast_matchers::MatchFinder::MatchResult const& result);
    void handleCompoundBlock(CompoundStmt const* block,
                             SourceManager& sm,
                             ast_matchers::MatchFinder::MatchResult const& result);
    void handleControlBody(CompoundStmt const* ctrlBody,
                           ASTContext& context,
                           size_t index,
                           std::vector<Token> const& tokens);

    std::vector<StringRef> _testBlockMacros;
    llvm::DenseMap<FileID, std::vector<Token>> _fileTokens;
    llvm::DenseSet<FileID> _processedFiles;
  };
} // namespace clang::tidy::aobus
