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
#include <clang/Basic/FileEntry.h>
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
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/MemoryBuffer.h>

#include <memory>
#include <utility>

namespace clang::tidy::aobus
{
  namespace
  {
    class ErrorDetector final : public DiagnosticConsumer
    {
    public:
      bool hasError() const { return _hasError; }

      void HandleDiagnostic(DiagnosticsEngine::Level level, Diagnostic const& info) override
      {
        DiagnosticConsumer::HandleDiagnostic(level, info);

        if (level == DiagnosticsEngine::Fatal || info.getID() == diag::warn_delete_incomplete ||
            (level == DiagnosticsEngine::Error &&
             info.getDiags()->getDiagnosticIDs()->isDefaultMappingAsError(info.getID())))
        {
          _hasError = true;
        }
      }

    private:
      bool _hasError = false;
    };

    struct Inspection final
    {
      llvm::function_ref<bool(Sema&)> inspect;
      FileReplacement const& replacement;
      bool passed = false;
    };

    class Inspector final : public SemaConsumer
    {
    public:
      Inspector(Inspection& inspection, FileEntry const& file)
        : _inspection{inspection}, _file{file}
      {
      }

      void InitializeSema(Sema& sema) override
      {
        _sema = &sema;
        _watcherPtr = llvm::makeIntrusiveRefCnt<CompletenessWatcher>(sema, _file, _inspection.replacement);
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
        llvm::for_each(group, [this](Decl const* declaration) { _watcherPtr->watch(*declaration); });
        return true;
      }

      void HandleTranslationUnit(ASTContext& context) override
      {
        if (!context.getDiagnostics().hasUncompilableErrorOccurred())
        {
          _watcherPtr->finish();
          _inspection.passed = _inspection.inspect(*_sema) && !_watcherPtr->hasQuestions();
        }
      }

    private:
      Inspection& _inspection;
      FileEntry const& _file;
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
      std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance& compiler, StringRef /*file*/) override
      {
        auto const optFile = compiler.getFileManager().getOptionalFileRef(_inspection.replacement.path);

        if (!optFile)
        {
          return nullptr;
        }

        return std::make_unique<Inspector>(_inspection, optFile->getFileEntry());
      }

    private:
      Inspection& _inspection;
    };
  } // namespace

  bool isAcceptableVariant(ASTContext const& context,
                           FileReplacement const& replacement,
                           llvm::function_ref<bool(Sema&)> inspect)
  {
    if (replacement.declarationOffset > replacement.text.size() ||
        replacement.declarationLength > replacement.text.size() - replacement.declarationOffset)
    {
      return false;
    }

    auto* original = compilerFor(context);

    // The original compiler owns the buffers of its own remapped files.
    if (original == nullptr || context.getDiagnostics().hasUncompilableErrorOccurred() ||
        !original->getPreprocessorOpts().RemappedFileBuffers.empty())
    {
      return false;
    }

    auto invocationPtr = std::make_shared<CompilerInvocation>(original->getInvocation());
    invocationPtr->getFrontendOpts().DisableFree = false;
    invocationPtr->getDependencyOutputOpts() = {};

    // The source manager of the new compiler takes the buffer.
    invocationPtr->getPreprocessorOpts().addRemappedFile(
      replacement.path, llvm::MemoryBuffer::getMemBufferCopy(replacement.text, replacement.path).release());

    auto inspection = Inspection{.inspect = inspect, .replacement = replacement};
    auto errors = ErrorDetector{};
    auto compiler = CompilerInstance{std::move(invocationPtr), original->getPCHContainerOperations()};
    compiler.setVirtualFileSystem(context.getSourceManager().getFileManager().getVirtualFileSystemPtr());
    compiler.createDiagnostics(&errors, false);
    compiler.getDiagnostics().setErrorLimit(0);
    compiler.getDiagnostics().setSeverity(diag::warn_delete_incomplete, diag::Severity::Error, SourceLocation{});
    compiler.createFileManager();
    compiler.createSourceManager();

    auto action = InspectAction{inspection};
    // ExecuteAction can also fail for warnings that -Werror promotes in the original compilation.
    compiler.ExecuteAction(action);
    return inspection.passed && !errors.hasError();
  }
} // namespace clang::tidy::aobus
