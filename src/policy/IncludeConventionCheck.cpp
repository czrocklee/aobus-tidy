// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "IncludeConventionCheck.h"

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
#include <clang/Basic/LLVM.h>
#include <clang/Basic/Module.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Lex/PPCallbacks.h>
#include <clang/Lex/Preprocessor.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>

#include <algorithm>
#include <memory>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    // NOLINTNEXTLINE(readability-identifier-naming) -- AST_MATCHER_P uses one name for a parameter and a private field.
    AST_MATCHER_P(Decl, precedesMainFileInclude, SourceLocation const*, lastInclude)
    {
      if (lastInclude->isInvalid() || Node.isImplicit() || isa<TranslationUnitDecl, LinkageSpecDecl>(Node))
      {
        return false;
      }

      auto const& sm = Finder->getASTContext().getSourceManager();
      auto const loc = sm.getExpansionLoc(Node.getLocation());
      // Both locations must be in the main file, so address order can reject
      // later declarations before the file lookup. The begin location has a
      // separate presumed-file requirement, including for split declarations.
      return loc.isValid() && sm.isBeforeInSLocAddrSpace(loc, *lastInclude) && sm.isWrittenInMainFile(loc) &&
             sm.isInMainFile(sm.getExpansionLoc(Node.getBeginLoc()));
    }

    class IncludeConventionPPCallbacks final : public PPCallbacks
    {
    public:
      explicit IncludeConventionPPCallbacks(IncludeConventionCheck& check, SourceManager const& sm)
        : _check{check}, _sm{sm}
      {
      }

      void InclusionDirective(SourceLocation hashLoc,
                              Token const& /*includeTok*/,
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
        _check.checkInclude(
          hashLoc, isAngled, fileName, file ? file->getName() : StringRef{}, filenameRange, fileType, _sm);
      }

    private:
      IncludeConventionCheck& _check;
      SourceManager const& _sm;
    };
  } // namespace

  IncludeConventionCheck::IncludeConventionCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _projectIncludePrefixes{utils::options::parseStringList(Options.get("ProjectIncludePrefixes", ""))}
    , _ignoredIncludes{utils::options::parseStringList(Options.get("IgnoredIncludes", ""))}
    , _ignoredIncludeSuffixes{utils::options::parseStringList(Options.get("IgnoredIncludeSuffixes", ""))}
    , _mapFilename{Options.get("SpellingMap", "").str()}
  {
    if (!_mapFilename.empty() && !_spellings.tryLoad(_mapFilename))
    {
      configurationDiag("cannot load include spelling map %0", DiagnosticIDs::Error) << _mapFilename;
    }
  }

  void IncludeConventionCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "ProjectIncludePrefixes", utils::options::serializeStringList(_projectIncludePrefixes));
    Options.store(options, "IgnoredIncludes", utils::options::serializeStringList(_ignoredIncludes));
    Options.store(options, "IgnoredIncludeSuffixes", utils::options::serializeStringList(_ignoredIncludeSuffixes));
    Options.store(options, "SpellingMap", _mapFilename);
  }

  void IncludeConventionCheck::registerPPCallbacks(SourceManager const& sm,
                                                   Preprocessor* pp,
                                                   Preprocessor* /*moduleExpanderPP*/)
  {
    pp->addPPCallbacks(std::make_unique<IncludeConventionPPCallbacks>(*this, sm));
  }

  void IncludeConventionCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    finder->addMatcher(decl(precedesMainFileInclude(&_lastMainFileIncludeLoc)).bind("decl"), this);
  }

  void IncludeConventionCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* decl = result.Nodes.getNodeAs<Decl>("decl");
    auto const loc = result.SourceManager->getExpansionLoc(decl->getLocation());

    if (_firstMainFileDeclarationLoc.isInvalid() || loc < _firstMainFileDeclarationLoc)
    {
      _firstMainFileDeclarationLoc = loc;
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
          diag(includeLoc, "#include directive appears after a C++ declaration; keep all includes before declarations");
        }
      }
    }

    _mainFileIncludeLocs.clear();
    _firstMainFileDeclarationLoc = SourceLocation{};
    _lastMainFileIncludeLoc = SourceLocation{};
  }

  void IncludeConventionCheck::checkInclude(SourceLocation hashLoc,
                                            bool isAngled,
                                            StringRef fileName,
                                            StringRef resolvedPath,
                                            CharSourceRange filenameRange,
                                            SrcMgr::CharacteristicKind fileType,
                                            SourceManager const& sm)
  {
    SourceLocation const includeLoc = sm.getExpansionLoc(hashLoc);

    // Order exemptions don't change how the include should be spelled.
    if (includeLoc.isValid() && sm.isWrittenInMainFile(includeLoc) && !llvm::is_contained(_ignoredIncludes, fileName) &&
        !llvm::any_of(_ignoredIncludeSuffixes, [&](StringRef suffix) { return resolvedPath.ends_with(suffix); }))
    {
      _mainFileIncludeLocs.push_back(includeLoc);
      _lastMainFileIncludeLoc = std::max(_lastMainFileIncludeLoc, includeLoc);
    }

    if (filenameRange.isInvalid())
    {
      return;
    }

    auto const loc = filenameRange.getBegin();

    if (loc.isInvalid() || loc.isMacroID() || sm.isInSystemHeader(loc))
    {
      return;
    }

    auto const expected = _spellings.lookup(resolvedPath, sm.getFileManager());

    if (!expected.empty() && fileName != expected)
    {
      diag(loc, "use the declared include path '%0' instead of '%1'") << expected << fileName;
      return;
    }

    if (isAngled && expected.empty())
    {
      return;
    }

    if (fileType == SrcMgr::C_System || fileType == SrcMgr::C_ExternCSystem)
    {
      if (!isAngled)
      {
        diag(loc, "system include '%0' should use angle brackets") << fileName;
      }

      return;
    }

    bool const isProject =
      llvm::any_of(_projectIncludePrefixes, [&](StringRef prefix) { return fileName.starts_with(prefix); });

    if (isAngled && !isProject)
    {
      diag(loc, "local include '%0' should use quotes") << fileName;
    }
    else if (!isAngled && isProject)
    {
      diag(loc, "project include '%0' should use angle brackets") << fileName;
    }
  }
} // namespace clang::tidy::aobus
