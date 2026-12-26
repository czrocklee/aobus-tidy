// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "ChronoNamingConventionCheck.h"

#include "FunctionNaming.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang-tidy/utils/OptionsUtils.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclBase.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/ADT/StringRef.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    // Match whole words and underscore or camelCase segments, not e.g. age in storage.
    bool endsWithNoun(StringRef name, StringRef noun)
    {
      if (noun.empty() || !name.ends_with_insensitive(noun))
      {
        return false;
      }

      auto const start = name.size() - noun.size();

      if (start == 0 || name[start - 1] == '_')
      {
        return true;
      }

      // STORAGE is one word, but HTTPTimeout has a word that starts after the capitals.
      auto const isUpper = [name](std::size_t index) { return isUppercase(static_cast<unsigned char>(name[index])); };
      return isUpper(start) && (!isUpper(start - 1) || (noun.size() > 1 && !isUpper(start + 1)));
    }

    bool endsWithApprovedNoun(StringRef name, llvm::ArrayRef<StringRef> nouns)
    {
      return std::ranges::any_of(nouns, [name](StringRef noun) { return endsWithNoun(name, noun); });
    }

    // This includes the lambdas and local classes in a function template.
    bool isInFunctionTemplate(NamedDecl const& declaration)
    {
      for (auto const* context = declaration.getDeclContext(); context != nullptr; context = context->getParent())
      {
        if (auto const* function = dyn_cast<FunctionDecl>(context);
            function != nullptr && function->getTemplatedKind() != FunctionDecl::TK_NonTemplate)
        {
          return true;
        }
      }

      return false;
    }

    // Factories and conversions can be named after their inputs rather than their return type.
    bool isConversionFunctionName(StringRef name, llvm::ArrayRef<StringRef> prefixes)
    {
      return std::ranges::any_of(prefixes,
                                 [name](StringRef prefix)
                                 {
                                   return name.starts_with(prefix) &&
                                          (name.size() == prefix.size() || name[prefix.size()] == '_' ||
                                           isUppercase(static_cast<unsigned char>(name[prefix.size()])));
                                 });
    }
  } // namespace

  ChronoNamingConventionCheck::ChronoNamingConventionCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}
    , _durationNouns{
        utils::options::parseStringList(Options.get("DurationNouns",
                    "duration;interval;timeout;delay;period;time;offset;threshold;"
                    "elapsed;length;latency;remaining;budget;span;age;delta;position;backoff;jitter;ttl;cooldown")),
      }
    , _timePointNouns{
        utils::options::parseStringList(Options.get("TimePointNouns", "time;timestamp;instant;deadline;point;epoch;mark;start;end;expiry;origin;now")),
      }
    , _genericSuffixes{
        utils::options::parseStringList(Options.get("GenericSuffixes", "time;duration;timestamp;instant")),
      }
    , _strongStems{
        utils::options::parseStringList(Options.get("StrongStems",
                    "elapsed;now;deadline;timeout;interval;delay;period;remaining;latency;epoch;"
                    "expiry;age;span;budget;delta;position;threshold;offset;length")),
      }
    , _conversionPrefixes{
        utils::options::parseStringList(Options.get("ConversionPrefixes", "from;to;as;make;parse;convert")),
      }
    , _shortTimePointNames{utils::options::parseStringList(Options.get("ShortTimePointNames", "tp"))}
    , _eventSuffix{Options.get("EventSuffix", "At")}
    , _samplePrefix{Options.get("SamplePrefix", "t")}
  {
  }

  void ChronoNamingConventionCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    Options.store(options, "DurationNouns", utils::options::serializeStringList(_durationNouns));
    Options.store(options, "TimePointNouns", utils::options::serializeStringList(_timePointNouns));
    Options.store(options, "GenericSuffixes", utils::options::serializeStringList(_genericSuffixes));
    Options.store(options, "StrongStems", utils::options::serializeStringList(_strongStems));
    Options.store(options, "ConversionPrefixes", utils::options::serializeStringList(_conversionPrefixes));
    Options.store(options, "ShortTimePointNames", utils::options::serializeStringList(_shortTimePointNames));
    Options.store(options, "EventSuffix", _eventSuffix);
    Options.store(options, "SamplePrefix", _samplePrefix);
  }

  bool ChronoNamingConventionCheck::isEventName(StringRef name) const
  {
    name = name.trim('_');

    if (_eventSuffix.empty() || name.size() <= _eventSuffix.size())
    {
      return false;
    }

    // In snake case, only the underscore marks the word: saved_at.
    return name.ends_with(_eventSuffix) ||
           (name.ends_with_insensitive(_eventSuffix) && name.drop_back(_eventSuffix.size()).ends_with('_'));
  }

  bool ChronoNamingConventionCheck::isShortTimePointName(StringRef name) const
  {
    auto const matches = [this](StringRef candidate)
    {
      return llvm::is_contained(_shortTimePointNames, candidate) ||
             (!_samplePrefix.empty() && candidate.consume_front(_samplePrefix) && !candidate.empty() &&
              std::ranges::all_of(
                candidate, [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)) != 0; }));
    };
    return matches(name) || matches(name.trim('_'));
  }

  StringRef ChronoNamingConventionCheck::redundantStem(StringRef name) const
  {
    for (StringRef suffix : _genericSuffixes)
    {
      if (!endsWithNoun(name, suffix) || name.size() == suffix.size())
      {
        continue;
      }

      StringRef stem = name.drop_back(suffix.size());
      stem.consume_back("_");

      if (endsWithApprovedNoun(stem, _strongStems) || isEventName(stem))
      {
        return stem;
      }
    }

    return {};
  }

  void ChronoNamingConventionCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;

    // duration<Rep> already fixes the category, unlike a bare Rep instantiated with a duration.
    auto const record =
      qualType(hasDeclaration(namedDecl(anyOf(classTemplateDecl(), classTemplateSpecializationDecl()),
                                        hasAnyName("::std::chrono::duration", "::std::chrono::time_point"))
                                .bind("chrono")));
    auto const target = pointee(hasCanonicalType(record));
    auto const chronoType = qualType(hasCanonicalType(anyOf(record, referenceType(target), pointerType(target))));
    finder->addMatcher(
      declaratorDecl(unless(isImplicit()), hasType(chronoType), unless(isInstantiated())).bind("decl"), this);
    finder->addMatcher(functionDecl(returns(chronoType), unless(isInstantiated())).bind("decl"), this);
  }

  void ChronoNamingConventionCheck::check(MatchFinder::MatchResult const& result)
  {
    auto const* decl = result.Nodes.getNodeAs<NamedDecl>("decl");
    auto const& sm = *result.SourceManager;

    if (decl == nullptr || decl->getIdentifier() == nullptr || decl->getName().empty() ||
        decl->isPlaceholderVar(getLangOpts()) || sm.isInSystemHeader(decl->getLocation()) ||
        sm.isMacroBodyExpansion(decl->getLocation()))
    {
      return;
    }

    if (isInFunctionTemplate(*decl))
    {
      return;
    }

    StringRef const name = decl->getName();
    // A trailing underscore marks a field. It is not part of the last word.
    StringRef const words = name.rtrim('_');

    if (auto const* function = dyn_cast<FunctionDecl>(decl);
        function != nullptr && (isConversionFunctionName(name, _conversionPrefixes) ||
                                !_checkedFunctions.insert(function->getCanonicalDecl()).second ||
                                function_naming::hasRequiredName(*function, sm)))
    {
      return;
    }

    StringRef const category = result.Nodes.getNodeAs<NamedDecl>("chrono")->getName();
    bool const timePoint = category == "time_point";
    auto const& nouns = timePoint ? _timePointNouns : _durationNouns;
    auto const hasApprovedEnding = [this, timePoint, &nouns](StringRef candidate)
    {
      return nouns.empty() || endsWithApprovedNoun(candidate, nouns) ||
             (timePoint && (isShortTimePointName(candidate) || isEventName(candidate)));
    };

    if (StringRef const stem = redundantStem(words); !stem.empty())
    {
      if (!timePoint && isEventName(stem))
      {
        diag(decl->getLocation(), "%0 name '%1' names an event instant ('%2'); name the span itself")
          << category << name << stem;
      }
      else if (!hasApprovedEnding(stem) || !redundantStem(stem).empty())
      {
        diag(decl->getLocation(), "%0 name '%1': replace '%2' and the generic suffix with a name for the %3")
          << category << name << stem << (timePoint ? "instant" : "span");
      }
      else
      {
        diag(decl->getLocation(),
             "redundant %0 name '%1': stem '%2' is already a complete time noun; drop the trailing suffix")
          << category << name << stem;
      }

      return;
    }

    if (hasApprovedEnding(words))
    {
      return;
    }

    std::string approved = llvm::join(nouns, ", ");

    if (timePoint && !_eventSuffix.empty())
    {
      approved += ", or an event followed by " + _eventSuffix.str() + " such as started" + _eventSuffix.str();
    }

    if (isa<FunctionDecl>(decl))
    {
      diag(decl->getLocation(), "%0-returning function '%1' must end with an approved noun (%2)")
        << category << name << approved;
    }
    else
    {
      auto const* variableKind = isa<ParmVarDecl>(decl) ? "parameter" : "variable";
      auto const* kind = isa<FieldDecl>(decl) ? "field" : variableKind;
      diag(decl->getLocation(), "%0 %1 '%2' must end with an approved noun (%3)")
        << category << kind << name << approved;
    }
  }
} // namespace clang::tidy::aobus
