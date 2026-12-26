// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "UseIfInitStatementCheck.h"

#include "analysis/ValueTypes.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/ClangTidyOptions.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/ASTTypeTraits.h>
#include <clang/AST/Attr.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/LambdaCapture.h>
#include <clang/AST/OperationKinds.h>
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Type.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Lex/Lexer.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <limits>
#include <optional>
#include <string>

using clang::ast_matchers::MatchFinder;

namespace clang::tidy::aobus
{
  namespace
  {
    // A later statement may use a saved pointer or view without naming the local again.
    // Follow member access until the value is read, not merely until the name is found.
    bool isValueRead(DeclRefExpr const* ref, ASTContext& context)
    {
      Expr const* expr = ref;

      while (true)
      {
        auto const parents = context.getParents(*expr);
        auto const* parent = parents.size() == 1 ? parents[0].get<Expr>() : nullptr;

        if (parent == nullptr)
        {
          return false;
        }

        if (auto const* cast = dyn_cast<ImplicitCastExpr>(parent); cast != nullptr)
        {
          if (auto const kind = cast->getCastKind();
              kind != CK_NoOp && kind != CK_DerivedToBase && kind != CK_UncheckedDerivedToBase)
          {
            // A pointer read from a field or binding can point back into the object.
            return kind == CK_LValueToRValue &&
                   (!cast->getType()->isPointerType() || (expr == ref && isa<VarDecl>(ref->getDecl())));
          }
        }
        else if (!isa<MemberExpr, ParenExpr>(parent))
        {
          return false;
        }

        expr = parent;
      }
    }

    // The last statement of a block that uses each variable or jumps to each label.
    // One traversal serves all declarations in the block.
    class BlockUses final : public RecursiveASTVisitor<BlockUses>
    {
    public:
      explicit BlockUses(CompoundStmt const& block)
      {
        for (auto* statement : block.body())
        {
          TraverseStmt(statement);
          ++_index;
        }
      }

      bool isUsedAfter(Decl const& decl, std::size_t statement) const
      {
        auto const last = _lastUse.find(&decl);
        return last != _lastUse.end() && last->second > statement;
      }

      bool VisitDeclRefExpr(DeclRefExpr* expr)
      {
        record(expr->getDecl());
        return true;
      }

      bool VisitLambdaExpr(LambdaExpr* lambda)
      {
        for (auto const& capture : lambda->captures())
        {
          if (capture.capturesVariable())
          {
            record(capture.getCapturedVar());
          }
        }

        return true;
      }

      bool VisitGotoStmt(GotoStmt* jump)
      {
        record(jump->getLabel());
        return true;
      }

      // Any indirect goto can use this address.
      bool VisitAddrLabelExpr(AddrLabelExpr* expr)
      {
        _lastUse[expr->getLabel()] = std::numeric_limits<std::size_t>::max();
        return true;
      }

    private:
      void record(Decl const* decl)
      {
        auto const* binding = dyn_cast<BindingDecl>(decl);
        auto& last = _lastUse[binding != nullptr ? binding->getDecomposedDecl() : decl];
        last = std::max(last, _index);
      }

      llvm::DenseMap<Decl const*, std::size_t> _lastUse;
      std::size_t _index = 0;
    };

    class UsageVisitor : public RecursiveASTVisitor<UsageVisitor>
    {
    public:
      explicit UsageVisitor(VarDecl* varDecl)
        : _varDecl{varDecl}
      {
      }

      bool isUsedOnlyIn(CompoundStmt const& block, std::size_t index, BlockUses const& uses)
      {
        _shortensLifetime = index + 1 != block.size();

        if (uses.isUsedAfter(*_varDecl, index))
        {
          return false;
        }

        if (_shortensLifetime)
        {
          if (auto const* record = _varDecl->getType()->getBaseElementTypeUnsafe()->getAsCXXRecordDecl();
              record != nullptr && !isFlatValueAggregate(*record))
          {
            return false;
          }

          // A structured binding of a tuple-like class calls get(), which can keep the address of the object.
          if (auto const* group = dyn_cast<DecompositionDecl>(_varDecl);
              group != nullptr &&
              llvm::any_of(
                group->bindings(), [](BindingDecl const* binding) { return binding->getHoldingVar() != nullptr; }))
          {
            return false;
          }

          if (!TraverseStmt(_varDecl->getInit()) || _found)
          {
            return false;
          }
        }

        auto* target = block.body_begin()[index];
        _target = target;
        // An init-statement would be skipped by a jump into its branch.
        return TraverseStmt(target) && _found &&
               llvm::none_of(_labels, [&](LabelDecl const* label) { return uses.isUsedAfter(*label, index); });
      }

      bool VisitLabelStmt(LabelStmt* statement)
      {
        _labels.push_back(statement->getDecl());
        return true;
      }

      bool VisitDeclRefExpr(DeclRefExpr* expr)
      {
        if (!isTarget(expr->getDecl()))
        {
          return true;
        }

        _found = true;
        return !_shortensLifetime || isValueRead(expr, _varDecl->getASTContext());
      }

      // An init-statement name cannot be redeclared in the outermost branch scope.
      bool VisitNamedDecl(NamedDecl* decl)
      {
        return _target == nullptr || !isTargetName(decl->getIdentifier()) || !isInBranchScope(*decl);
      }

      // using enum declares each enumerator.
      bool VisitUsingEnumDecl(UsingEnumDecl* decl)
      {
        return _target == nullptr ||
               llvm::none_of(decl->shadows(),
                             [this](UsingShadowDecl const* shadow) { return isTargetName(shadow->getIdentifier()); }) ||
               !isInBranchScope(*decl);
      }

      bool VisitLambdaExpr(LambdaExpr* lambda)
      {
        return std::ranges::none_of(lambda->captures(),
                                    [this](LambdaCapture const& capture)
                                    { return capture.capturesVariable() && isTarget(capture.getCapturedVar()); });
      }

    private:
      bool isTargetName(IdentifierInfo const* name) const
      {
        auto const* group = dyn_cast<DecompositionDecl>(_varDecl);
        return name != nullptr && (group != nullptr ? std::ranges::any_of(group->bindings(),
                                                                          [name](BindingDecl const* binding)
                                                                          { return binding->getIdentifier() == name; })
                                                    : _varDecl->getIdentifier() == name);
      }

      bool isTarget(ValueDecl const* decl) const
      {
        auto const* binding = dyn_cast<BindingDecl>(decl);
        return decl == _varDecl || (binding != nullptr && binding->getDecomposedDecl() == _varDecl);
      }

      bool isInBranchScope(NamedDecl const& decl) const
      {
        auto& context = decl.getASTContext();
        auto node = DynTypedNode::create(decl);

        while (true)
        {
          auto const parents = context.getParents(node);

          if (parents.size() != 1)
          {
            return true;
          }

          node = parents[0];
          auto const* stmt = node.get<Stmt>();

          if (stmt == _target || (stmt != nullptr && isa<CompoundStmt>(stmt)))
          {
            return stmt == _target || std::ranges::contains(_target->children(), stmt);
          }

          if (stmt != nullptr && !isa<DeclStmt, SwitchCase, LabelStmt, AttributedStmt>(stmt))
          {
            return false;
          }
        }
      }

      VarDecl* _varDecl;
      Stmt const* _target{};
      llvm::SmallVector<LabelDecl const*, 4> _labels;
      bool _shortensLifetime{false};
      bool _found{false};
    };

    bool isEligibleVarDecl(VarDecl const* varDecl, DeclStmt const* decl, SourceManager const& sm)
    {
      if (varDecl == nullptr || !varDecl->hasInit() || varDecl->isConstexpr() || !varDecl->hasLocalStorage())
      {
        return false;
      }

      auto const type = varDecl->getType();

      // A destructor or a cleanup function would run earlier.
      if (type->isDependentType() || type->isReferenceType() || type.isDestructedType() != QualType::DK_none ||
          varDecl->hasAttr<CleanupAttr>())
      {
        return false;
      }

      auto const declRange = decl->getSourceRange();
      return sm.getSpellingLineNumber(declRange.getBegin()) == sm.getSpellingLineNumber(declRange.getEnd());
    }

    bool isEligibleControlStmt(Stmt const* target)
    {
      // An init-statement would have to go into the macro.
      if (target->getBeginLoc().isMacroID())
      {
        return false;
      }

      if (auto const* ifStmt = dyn_cast<IfStmt>(target); ifStmt != nullptr)
      {
        return !ifStmt->isConsteval() && !ifStmt->hasInitStorage() && ifStmt->getConditionVariable() == nullptr;
      }

      if (auto const* switchStmt = dyn_cast<SwitchStmt>(target); switchStmt != nullptr)
      {
        return !switchStmt->hasInitStorage() && switchStmt->getConditionVariable() == nullptr;
      }

      return false;
    }
  } // namespace

  UseIfInitStatementCheck::UseIfInitStatementCheck(StringRef name, ClangTidyContext* context)
    : ClangTidyCheck{name, context}, _raii{Options}, _maxDeclarationLength{Options.get("MaxDeclarationLength", 60U)}
  {
  }

  void UseIfInitStatementCheck::storeOptions(ClangTidyOptions::OptionMap& options)
  {
    _raii.storeOptions(Options, options);
    Options.store(options, "MaxDeclarationLength", _maxDeclarationLength);
  }

  void UseIfInitStatementCheck::registerPPCallbacks(SourceManager const& /*sm*/,
                                                    Preprocessor* pp,
                                                    Preprocessor* /*moduleExpanderPP*/)
  {
    _conditionalCode.attach(*pp);
  }

  void UseIfInitStatementCheck::registerMatchers(MatchFinder* finder)
  {
    using namespace clang::ast_matchers;
    finder->addMatcher(compoundStmt(unless(isInTemplateInstantiation())).bind("block"), this);
    finder->addMatcher(ifStmt(hasConditionVariableStatement(declStmt(hasSingleDecl(varDecl().bind("condVar")))),
                              unless(hasInitStatement(anything())),
                              unless(isInTemplateInstantiation())),
                       this);
  }

  void UseIfInitStatementCheck::check(MatchFinder::MatchResult const& result)
  {
    if (result.Nodes.getNodeAs<VarDecl>("condVar") != nullptr)
    {
      handleImplicitIf(result);
    }
    else
    {
      handleExplicitBlock(result);
    }
  }

  void UseIfInitStatementCheck::handleImplicitIf(MatchFinder::MatchResult const& result)
  {
    auto const* condVar = result.Nodes.getNodeAs<VarDecl>("condVar");
    auto const loc = condVar->getBeginLoc();

    if (loc.isMacroID() || result.SourceManager->isInSystemHeader(loc))
    {
      return;
    }

    diag(loc, "prefer explicit init-statement style; test the initialized variable separately");
  }

  void UseIfInitStatementCheck::handleExplicitBlock(MatchFinder::MatchResult const& result)
  {
    auto const& sm = *result.SourceManager;
    auto const* block = result.Nodes.getNodeAs<CompoundStmt>("block");

    if (block->size() < 2)
    {
      return;
    }

    auto const body = block->body();
    auto optUses = std::optional<BlockUses>{};

    for (auto const* target = std::next(body.begin()); target != body.end(); ++target)
    {
      auto* decl = dyn_cast_or_null<DeclStmt>(*std::prev(target));

      if (decl == nullptr || !decl->isSingleDecl() || !isEligibleControlStmt(*target) ||
          decl->getBeginLoc().isMacroID() || sm.isInSystemHeader(decl->getBeginLoc()))
      {
        continue;
      }

      auto* varDecl = dyn_cast<VarDecl>(decl->getSingleDecl());

      if (!isEligibleVarDecl(varDecl, decl, sm))
      {
        continue;
      }

      auto const declText =
        Lexer::getSourceText(CharSourceRange::getTokenRange(varDecl->getBeginLoc(), varDecl->getEndLoc()),
                             sm,
                             result.Context->getLangOpts());

      auto const isMentionedLater = [&](NamedDecl const* name)
      { return _conditionalCode.canMention(name->getName(), (*target)->getEndLoc(), block->getEndLoc()); };
      auto const* group = dyn_cast<DecompositionDecl>(varDecl);

      // Another configuration can declare the variable differently, omit the statement or use the variable later.
      if (_conditionalCode.isDividedBetween(decl->getBeginLoc(), (*target)->getBeginLoc()) ||
          (group != nullptr ? llvm::any_of(group->bindings(), isMentionedLater) : isMentionedLater(varDecl)))
      {
        continue;
      }

      if (!optUses)
      {
        optUses.emplace(*block);
      }

      // Moving a guard into the init-statement could release its resource at
      // the end of the if or switch, even if nothing reads it afterward.
      if (declText.empty() || declText.size() > _maxDeclarationLength ||
          _raii.isScopedOrRaiiType(varDecl->getType(), *result.Context) ||
          !UsageVisitor{varDecl}.isUsedOnlyIn(*block, static_cast<std::size_t>(target - body.begin()), *optUses))
      {
        continue;
      }

      auto const varName = group != nullptr ? "[...]" : "'" + varDecl->getName().str() + "'";
      diag(decl->getBeginLoc(),
           "variable %0 is only used inside the following '%1' statement; move its "
           "declaration into the init-statement")
        << varName << (isa<IfStmt>(*target) ? "if" : "switch");
    }
  }
} // namespace clang::tidy::aobus
