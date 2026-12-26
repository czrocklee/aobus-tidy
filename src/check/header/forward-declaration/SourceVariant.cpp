// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "SourceVariant.h"

#include "CompletenessWatcher.h"
#include "analysis/SemaQuery.h"

#include <clang/AST/ASTConsumer.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/DeclGroup.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/DiagnosticIDs.h>
#include <clang/Basic/DiagnosticOptions.h>
#include <clang/Basic/DiagnosticSema.h>
#include <clang/Basic/FileManager.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/CompilerInvocation.h>
#include <clang/Frontend/DependencyOutputOptions.h>
#include <clang/Frontend/FrontendAction.h>
#include <clang/Frontend/FrontendOptions.h>
#include <clang/Lex/PreprocessorOptions.h>
#include <clang/Sema/ExternalSemaSource.h>
#include <clang/Sema/MultiplexExternalSemaSource.h>
#include <clang/Sema/Sema.h>
#include <clang/Sema/SemaConsumer.h>
#include <llvm/ADT/IntrusiveRefCntPtr.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/ADT/SmallString.h>
#include <llvm/ADT/StringSet.h>
#include <llvm/Support/MemoryBuffer.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace clang::tidy::aobus
{
  namespace
  {
    constexpr std::uint32_t kInlineMessageCapacity = 256;

    class ErrorCollector final : public DiagnosticConsumer
    {
    public:
      std::vector<std::string> const& getErrors() const { return _errors; }

      void HandleDiagnostic(DiagnosticsEngine::Level level, Diagnostic const& info) override
      {
        DiagnosticConsumer::HandleDiagnostic(level, info);

        if (level != DiagnosticsEngine::Note)
        {
          _isInError = isError(level, info);
        }

        if (_isInError)
        {
          auto text = SmallString<kInlineMessageCapacity>{};
          info.FormatDiagnostic(text);

          if (level != DiagnosticsEngine::Note)
          {
            _errors.emplace_back();
          }

          _errors.back() += text.str().str() + '\n';
        }
      }

    private:
      // The original compilation can also have warnings that -Werror turns into errors.
      static bool isError(DiagnosticsEngine::Level level, Diagnostic const& info)
      {
        return level == DiagnosticsEngine::Fatal || info.getID() == diag::warn_delete_incomplete ||
               (level == DiagnosticsEngine::Error &&
                info.getDiags()->getDiagnosticIDs()->isDefaultMappingAsError(info.getID()));
      }

      std::vector<std::string> _errors;
      bool _isInError = false;
    };

    // What to do with a translation unit that has no errors, and what happened then.
    struct Inspection final
    {
      llvm::function_ref<void(Sema&)> inspect;
      llvm::StringSet<> replacedFiles;
      std::vector<std::string> questions;
      bool wasInspected = false;
    };

    class Inspector final : public SemaConsumer
    {
    public:
      explicit Inspector(Inspection& inspection)
        : _inspection{inspection}
      {
      }

      void InitializeSema(Sema& sema) override
      {
        _sema = &sema;
        _watcherPtr = llvm::makeIntrusiveRefCnt<CompletenessWatcher>(sema);
        auto& context = sema.getASTContext();

        // A precompiled header also comes from an external source.
        if (auto* other = dyn_cast_or_null<ExternalSemaSource>(context.getExternalSource()); other != nullptr)
        {
          context.setExternalSource(
            llvm::makeIntrusiveRefCnt<MultiplexExternalSemaSource>(llvm::IntrusiveRefCntPtr{other}, _watcherPtr));
        }
        else
        {
          context.setExternalSource(_watcherPtr);
        }
      }

      bool HandleTopLevelDecl(DeclGroupRef group) override
      {
        llvm::for_each(
          group, [this](Decl const* declaration) { _watcherPtr->watch(*declaration, _inspection.replacedFiles); });
        return true;
      }

      void HandleTranslationUnit(ASTContext& context) override
      {
        if (!context.getDiagnostics().hasUncompilableErrorOccurred())
        {
          _watcherPtr->finish();
          _inspection.wasInspected = true;
          _inspection.inspect(*_sema);
        }

        _inspection.questions = _watcherPtr->describeQuestions();
      }

    private:
      Inspection& _inspection;
      Sema* _sema = nullptr;
      llvm::IntrusiveRefCntPtr<CompletenessWatcher> _watcherPtr;
    };

    class InspectAction final : public ASTFrontendAction
    {
    public:
      explicit InspectAction(Inspection& inspection)
        : _inspection{inspection}
      {
      }

    protected:
      std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance& /*compiler*/, StringRef /*file*/) override
      {
        return std::make_unique<Inspector>(_inspection);
      }

    private:
      Inspection& _inspection;
    };
  } // namespace

  std::optional<std::vector<std::string>> compileVariant(ASTContext const& context,
                                                         ArrayRef<FileReplacement> replacements,
                                                         llvm::function_ref<void(Sema&)> inspect)
  {
    auto* original = compilerFor(context);

    // The original compiler owns the buffers of its own remapped files.
    if (original == nullptr || context.getDiagnostics().hasUncompilableErrorOccurred() ||
        !original->getPreprocessorOpts().RemappedFileBuffers.empty())
    {
      return std::nullopt;
    }

    auto invocationPtr = std::make_shared<CompilerInvocation>(original->getInvocation());
    invocationPtr->getFrontendOpts().DisableFree = false;
    invocationPtr->getDependencyOutputOpts() = {};

    auto inspection = Inspection{.inspect = inspect};

    for (auto const& [path, text] : replacements)
    {
      inspection.replacedFiles.insert(path);
      // The source manager of the new compiler takes the buffer.
      invocationPtr->getPreprocessorOpts().addRemappedFile(
        path, llvm::MemoryBuffer::getMemBufferCopy(text, path).release());
    }

    auto collector = ErrorCollector{};
    auto compiler = CompilerInstance{std::move(invocationPtr), original->getPCHContainerOperations()};
    compiler.setVirtualFileSystem(context.getSourceManager().getFileManager().getVirtualFileSystemPtr());
    compiler.createDiagnostics(&collector, false);
    compiler.getDiagnostics().setErrorLimit(0);
    compiler.getDiagnostics().setSeverity(diag::warn_delete_incomplete, diag::Severity::Error, SourceLocation{});
    compiler.createFileManager();
    compiler.createSourceManager();

    auto action = InspectAction{inspection};
    compiler.ExecuteAction(action);
    auto problems = std::move(inspection.questions);
    llvm::append_range(problems, collector.getErrors());
    return inspection.wasInspected || !problems.empty() ? std::optional{std::move(problems)} : std::nullopt;
  }
} // namespace clang::tidy::aobus
