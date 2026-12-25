// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "SpdxLicenseHeaderCheck.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>

using namespace clang::ast_matchers;

namespace clang::tidy::aobus
{
  SpdxLicenseHeaderCheck::SpdxLicenseHeaderCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}, _requiredLicense{Options.get("RequiredLicense", "").trim().str()}
  {
  }

  void SpdxLicenseHeaderCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "RequiredLicense", _requiredLicense);
  }

  void SpdxLicenseHeaderCheck::registerMatchers(MatchFinder* finder)
  {
    finder->addMatcher(translationUnitDecl(), this);
  }

  void SpdxLicenseHeaderCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const fid = sm.getMainFileID();
    auto buf = sm.getBufferData(fid);
    buf.consume_front("\xEF\xBB\xBF");

    if (buf.empty())
    {
      return;
    }

    auto firstLine = buf.take_until([](char character) { return isVerticalWhitespace(character); });
    auto const identifier = firstLine.consume_front("// SPDX-License-Identifier: ") ? firstLine.trim() : StringRef{};

    if (auto const loc = sm.getLocForStartOfFile(fid); _requiredLicense.empty())
    {
      if (identifier.empty())
      {
        diag(loc, "file must start with an SPDX license identifier");
      }
    }
    else if (identifier != _requiredLicense)
    {
      diag(loc, "file must start with '// SPDX-License-Identifier: %0'") << _requiredLicense;
    }
  }
} // namespace clang::tidy::aobus
