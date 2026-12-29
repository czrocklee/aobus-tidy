// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "IncludeConventionCheck.h"

#include "analysis/SourceLocations.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchersMacros.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/DiagnosticIDs.h>
#include <clang/Basic/FileEntry.h>
#include <clang/Basic/IdentifierTable.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/Module.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Lex/HeaderSearch.h>
#include <clang/Lex/MacroArgs.h>
#include <clang/Lex/MacroInfo.h>
#include <clang/Lex/PPCallbacks.h>
#include <clang/Lex/Preprocessor.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4100)
#endif
    // NOLINTNEXTLINE(readability-identifier-naming) -- AST_MATCHER_P uses one name for a parameter and a private field.
    AST_MATCHER_P(Decl, precedesMainFileInclude, SourceLocation const*, lastInclude)
    {
      if (lastInclude->isInvalid() || Node.isImplicit() ||
          // These declare nothing by themselves, and a block can deliberately contain the include.
          isa<TranslationUnitDecl, LinkageSpecDecl, ExportDecl, EmptyDecl, PragmaCommentDecl, PragmaDetectMismatchDecl>(
            Node))
      {
        return false;
      }

      auto const& sm = Finder->getASTContext().getSourceManager();
      // An include can supply part of a declaration before its name. Both the start and the include must be in the
      // main file, so address order can reject later declarations before the file lookup.
      auto const begin = sm.getExpansionLoc(Node.getBeginLoc());
      return begin.isValid() && sm.isBeforeInSLocAddrSpace(begin, *lastInclude) && sm.isWrittenInMainFile(begin) &&
             sm.isInMainFile(begin);
    }
#ifdef _MSC_VER
#pragma warning(pop)
#endif

    class IncludeConventionPPCallbacks final : public PPCallbacks
    {
    public:
      explicit IncludeConventionPPCallbacks(IncludeConventionCheck& check, Preprocessor& pp)
        : _check{check}, _pp{pp}
      {
      }

      void MacroExpands(Token const& name,
                        MacroDefinition const& /*macro*/,
                        SourceRange /*range*/,
                        MacroArgs const* /*args*/) override
      {
        if (name.getIdentifierInfo()->isStr("__has_include_next"))
        {
          _check.noteIncludeNext(name.getLocation(), _pp.getSourceManager());
        }
      }

      void InclusionDirective(SourceLocation hashLoc,
                              Token const& includeTok,
                              StringRef fileName,
                              bool isAngled,
                              CharSourceRange filenameRange,
                              OptionalFileEntryRef file,
                              StringRef /*searchPath*/,
                              StringRef /*relativePath*/,
                              Module const* /*suggestedModule*/,
                              bool /*moduleImported*/,
                              SrcMgr::CharacteristicKind fileType) override
      {
        auto const* identifier = includeTok.getIdentifierInfo();
        _check.checkInclude(
          {
            .hashLoc = hashLoc,
            .isNext = identifier != nullptr && identifier->isStr("include_next"),
            .isAngled = isAngled,
            .fileName = fileName,
            .filenameRange = filenameRange,
            .file = file,
            .fileType = fileType,
          },
          _pp);
      }

    private:
      IncludeConventionCheck& _check;
      Preprocessor& _pp;
    };

    enum class LookupMatch : std::uint8_t
    {
      None,
      SameFile,
      SameSearchPosition,
    };

    LookupMatch compareDelimiters(IncludeConventionCheck::Directive const& directive, Preprocessor& pp)
    {
      // LookupFile takes a bare name and cannot tell where the preprocessor would end it.
      if (directive.fileName.contains(directive.isAngled ? '"' : '>'))
      {
        return LookupMatch::None;
      }

      auto const lookup = [&](bool isAngled, ConstSearchDirIterator& position)
      {
        return pp.LookupFile(directive.filenameRange.getBegin(),
                             directive.fileName,
                             isAngled,
                             nullptr,
                             nullptr,
                             &position,
                             nullptr,
                             nullptr,
                             nullptr,
                             nullptr,
                             nullptr,
                             /*SkipCache=*/true,
                             /*OpenFile=*/false,
                             /*CacheFailures=*/false);
      };

      // Through a link in another directory, the file could include other neighbors.
      auto other = ConstSearchDirIterator{nullptr};

      if (auto const file = lookup(!directive.isAngled, other);
          !file || *file != *directive.file || &file->getDir().getDirEntry() != &directive.file->getDir().getDirEntry())
      {
        return LookupMatch::None;
      }

      // A quoted lookup beside the includer can bypass a matching -I entry.
      auto original = ConstSearchDirIterator{nullptr};
      return lookup(directive.isAngled, original) && original == other ? LookupMatch::SameSearchPosition
                                                                       : LookupMatch::SameFile;
    }
  } // namespace

  IncludeConventionCheck::IncludeConventionCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _projectIncludePrefixes{utils::options::parseStringList(Options.get("ProjectIncludePrefixes", ""))}
    , _ignoredIncludes{utils::options::parseStringList(Options.get("IgnoredIncludes", ""))}
    , _ignoredIncludeSuffixes{utils::options::parseStringList(Options.get("IgnoredIncludeSuffixes", ""))}
    , _mapFilename{Options.get("SpellingMap", "").str()}
  {
    if (_mapFilename.empty())
    {
      return;
    }

    if (auto error = _spellings.load(_mapFilename); error)
    {
      configurationDiag("cannot load include spelling map '%0': %1", DiagnosticIDs::Error)
        << _mapFilename << llvm::toString(std::move(error));
    }
  }

  void IncludeConventionCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "ProjectIncludePrefixes", utils::options::serializeStringList(_projectIncludePrefixes));
    Options.store(options, "IgnoredIncludes", utils::options::serializeStringList(_ignoredIncludes));
    Options.store(options, "IgnoredIncludeSuffixes", utils::options::serializeStringList(_ignoredIncludeSuffixes));
    Options.store(options, "SpellingMap", _mapFilename);
  }

  void IncludeConventionCheck::registerPPCallbacks(SourceManager const& /*sm*/,
                                                   Preprocessor* pp,
                                                   Preprocessor* /*moduleExpanderPP*/)
  {
    pp->addPPCallbacks(std::make_unique<IncludeConventionPPCallbacks>(*this, *pp));
  }

  void IncludeConventionCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(decl(precedesMainFileInclude(&_lastMainFileIncludeLoc)).bind("decl"), this);
  }

  void IncludeConventionCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* decl = result.Nodes.getNodeAs<Decl>("decl");
    auto const& sm = *result.SourceManager;
    auto const range = sm.getExpansionRange(decl->getSourceRange());

    if (_firstMainFileDeclarationLoc.isInvalid() || range.getBegin() < _firstMainFileDeclarationLoc)
    {
      _firstMainFileDeclarationLoc = range.getBegin();
    }

    // The declaration can end in an included file, before another include in the main file.
    if (range.isValid())
    {
      llvm::erase_if(_mainFileIncludeLocs,
                     [&](SourceLocation include)
                     { return sm.isPointWithin(include, range.getBegin(), range.getEnd()); });
    }
  }

  void IncludeConventionCheck::onEndOfTranslationUnit()
  {
    if (_firstMainFileDeclarationLoc.isValid())
    {
      for (SourceLocation const includeLoc : _mainFileIncludeLocs)
      {
        if (_firstMainFileDeclarationLoc < includeLoc)
        {
          diag(includeLoc, "#include directive appears after a declaration; keep all includes before declarations");
        }
      }
    }

    for (auto const& warning : _pendingDelimiters)
    {
      warnDelimiter(warning.loc, warning.fileName, warning.isAngled, warning.isSystem);
    }

    _pendingDelimiters.clear();
    _mainFileIncludeLocs.clear();
    _firstMainFileDeclarationLoc = SourceLocation{};
    _lastMainFileIncludeLoc = SourceLocation{};
  }

  void IncludeConventionCheck::checkInclude(Directive const& directive, Preprocessor& pp)
  {
    auto const& sm = pp.getSourceManager();
    auto const fileName = directive.fileName;
    auto const resolvedPath = directive.file ? directive.file->getName() : StringRef{};
    SourceLocation const includeLoc = sm.getExpansionLoc(directive.hashLoc);

    // An include that the command line added has no line to change.
    if (includeLoc.isInvalid() || sm.isWrittenInBuiltinFile(includeLoc) || sm.isWrittenInCommandLineFile(includeLoc))
    {
      return;
    }

    // Order exemptions don't change how the include should be spelled.
    if (sm.isWrittenInMainFile(includeLoc) && !llvm::is_contained(_ignoredIncludes, fileName) &&
        !llvm::any_of(_ignoredIncludeSuffixes, [&](StringRef suffix) { return resolvedPath.ends_with(suffix); }))
    {
      _mainFileIncludeLocs.push_back(includeLoc);
      _lastMainFileIncludeLoc = std::max(_lastMainFileIncludeLoc, includeLoc);
    }

    if (directive.isNext)
    {
      noteIncludeNext(includeLoc, sm);
      return;
    }

    if (directive.filenameRange.isInvalid() || !directive.file)
    {
      return;
    }

    auto const loc = directive.filenameRange.getBegin();

    if (!isUserFileLocation(loc, sm))
    {
      return;
    }

    auto const expected = _spellings.lookup(*directive.file, sm.getFileManager());

    if (!expected.empty() && fileName != expected)
    {
      diag(loc, "use the declared include path '%0' instead of '%1'") << expected << fileName;
      return;
    }

    bool const isSystem = directive.fileType == SrcMgr::C_System || directive.fileType == SrcMgr::C_ExternCSystem;
    bool const isProject =
      llvm::any_of(_projectIncludePrefixes, [&](StringRef prefix) { return fileName.starts_with(prefix); });

    // Only the map can tell that a header found in the angled search path is local.
    if (bool const isLocal = !isSystem && !isProject; directive.isAngled != isLocal || (isLocal && expected.empty()))
    {
      return;
    }

    if (auto const match = compareDelimiters(directive, pp); match == LookupMatch::SameSearchPosition)
    {
      warnDelimiter(loc, fileName, directive.isAngled, isSystem);
    }
    else if (match == LookupMatch::SameFile)
    {
      // Only the header itself can tell whether it continues the search.
      _pendingDelimiters.push_back({
        .hashLoc = includeLoc,
        .loc = loc,
        .fileName = fileName.str(),
        .isAngled = directive.isAngled,
        .isSystem = isSystem,
      });
    }
  }

  void IncludeConventionCheck::noteIncludeNext(SourceLocation loc, SourceManager const& sm)
  {
    auto const parent = sm.getIncludeLoc(sm.getFileID(sm.getExpansionLoc(loc)));
    llvm::erase_if(_pendingDelimiters,
                   [parent](DelimiterWarning const& warning)
                   { return warning.hashLoc <= parent && parent <= warning.loc; });
  }

  void IncludeConventionCheck::warnDelimiter(SourceLocation loc, StringRef fileName, bool isAngled, bool isSystem)
  {
    diag(loc, "%select{project|system|local}0 include '%1' should use %select{quotes|angle brackets}2")
      << (isAngled ? 2 : static_cast<std::int32_t>(isSystem)) << fileName << !isAngled;
  }
} // namespace clang::tidy::aobus
