// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <clang/Basic/SourceLocation.h>
#include <clang/Sema/ExternalSemaSource.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/SmallPtrSet.h>

namespace clang
{
  class CXXRecordDecl;
  class Decl;
  class FileEntry;
  class Sema;
  class TagDecl;
  class ValueDecl;
} // namespace clang

namespace clang::tidy::aobus
{
  struct FileReplacement;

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
    CompletenessWatcher(Sema& sema, FileEntry const& file, FileReplacement const& replacement)
      : _sema{sema}, _file{file}, _replacement{replacement}
    {
    }

    /// Watches classes introduced by the generated forward declarations, including later redeclarations.
    void watch(Decl const& declaration);

    /// Completes the questions at the end of a valid translation unit. This instantiates what the main file names for a
    /// watched class, but only its users would instantiate.
    void finish();

    bool hasQuestions() const { return !_triggers.empty(); }

    void CompleteType(TagDecl* tag) override;

  private:
    bool isWatched(CXXRecordDecl const& record) const;
    bool containsWatchedClass(ValueDecl const& declaration) const;
    void instantiate(ValueDecl& declaration, SourceLocation location);

    Sema& _sema;
    FileEntry const& _file;
    FileReplacement const& _replacement;
    llvm::SmallPtrSet<CXXRecordDecl const*, 8> _classes;
    // Questions at the same location are covered by the same snapshot comparison, regardless of the class.
    llvm::DenseSet<SourceLocation> _triggers;
    bool _isAskingForUsers = false;
  };
} // namespace clang::tidy::aobus
