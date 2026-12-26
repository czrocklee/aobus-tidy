// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/Basic/SourceLocation.h>
#include <clang/Sema/ExternalSemaSource.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/StringSet.h>

#include <string>
#include <vector>

namespace clang
{
  class CXXRecordDecl;
  class Decl;
  class Sema;
  class TagDecl;
  class ValueDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  /// Finds code that compiles with an incomplete class, but can mean something else then. A constraint, a type trait or
  /// overload resolution does not fail for such a class. It quietly takes another way.
  ///
  /// Clang asks its external source for the definition before it treats a class as incomplete, whatever the reason. So
  /// this notices each time that the answer matters, without knowing the rule behind it. It leaves out what the
  /// snapshots of both programs show: evaluated code and the expressions of declarations, see takeSnapshot().
  ///
  /// It cannot notice what Clang has not analyzed yet, that is, code that depends on a template parameter.
  class CompletenessWatcher final : public ExternalSemaSource
  {
  public:
    explicit CompletenessWatcher(Sema& sema)
      : _sema{sema}
    {
    }

    /// Watches the incomplete classes that the declaration declares, if it stands in one of the files.
    void watch(Decl const& declaration, llvm::StringSet<> const& files);

    /// Completes the questions at the end of a valid translation unit. This instantiates what the main file names for a
    /// watched class, but only its users would instantiate.
    void finish();

    /// A sentence for each class whose definition matters.
    std::vector<std::string> describeQuestions() const;

    void CompleteType(TagDecl* tag) override;

  private:
    struct Question final
    {
      CXXRecordDecl const* record = nullptr;
      // The code that makes Clang ask, if a comparison would show another choice there.
      SourceLocation trigger;

      bool operator==(Question const&) const = default;
    };

    bool isWatched(CXXRecordDecl const& record) const;
    bool containsWatchedClass(ValueDecl const& declaration) const;
    void instantiate(ValueDecl& declaration, SourceLocation location);

    Sema& _sema;
    llvm::SmallPtrSet<CXXRecordDecl const*, 8> _classes;
    std::vector<Question> _questions;
    bool _isAskingForUsers = false;
  };
} // namespace clang::tidy::aobus
