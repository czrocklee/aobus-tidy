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

    // The tokens [begin, end) of one directive, including its continued lines.
    struct Directive final
    {
      size_t begin = 0;
      size_t end = 0;
      StringRef keyword;
    };

    struct FileTokens final
    {
      std::vector<Token> tokens;
      std::vector<Directive> directives;
      bool checkedMacros = false;
    };

  private:
    FileTokens& getTokens(FileID fid, SourceManager const& sm);
    void checkBlockMacros(FileTokens& file, StringRef buffer, SourceManager const& sm);
    void checkSpacingBefore(size_t tokenIndex,
                            FileTokens const& file,
                            StringRef buffer,
                            SourceManager const& sm,
                            StringRef stmtName);
    void checkControlStatement(Stmt const* control, ASTContext& context);
    void checkBlockStart(SourceLocation loc, SourceManager const& sm);
    void checkBlockEnd(CompoundStmt const* block, ASTContext& context);
    void checkSpacingAfterBlock(size_t rBraceIndex, size_t endIndex, FileTokens const& file, SourceManager const& sm);

    void handleControlBody(CompoundStmt const* ctrlBody, ASTContext& context, size_t index, FileTokens const& file);

    std::vector<StringRef> _testBlockMacros;
    llvm::DenseMap<FileID, FileTokens> _fileTokens;
  };
} // namespace clang::tidy::aobus
