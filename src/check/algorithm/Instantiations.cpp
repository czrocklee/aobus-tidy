// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "Instantiations.h"

#include <clang-tidy/ClangTidyCheck.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Basic/LLVM.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/ScopeExit.h>

#include <utility>

namespace clang::tidy::aobus
{
  namespace
  {
    // For overloaded comparisons Clang stores the operator token in getRParenLoc(). For an ordinary call the
    // closing ')' stays the same even if another instantiation calls a function object instead of a method.
    SourceLocation placeOf(Expr const& expression)
    {
      auto const* call = dyn_cast<CallExpr>(&expression);
      return call != nullptr ? call->getRParenLoc() : expression.getExprLoc();
    }

    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    class InstantiationVisitor final : public RecursiveASTVisitor<InstantiationVisitor>
    {
    public:
      InstantiationVisitor(llvm::ArrayRef<Finding> findings, SourceManager const& sources)
        : _sources{sources}
      {
        for (auto const& finding : findings)
        {
          auto const [place, inserted] = _places.try_emplace(placeOf(*finding.expression), &finding);

          if (!inserted && place->second != nullptr && place->second->message != finding.message)
          {
            place->second = nullptr;
          }

          // A rewritten != contributes one vote, not another for the == synthesized inside it.
          auto const* rewritten = dyn_cast<CXXRewrittenBinaryOperator>(finding.expression);
          _findings.insert(rewritten != nullptr ? rewritten->getDecomposedForm().InnerBinOp : finding.expression);
        }
      }

      bool shouldVisitTemplateInstantiations() const { return true; }
      // This includes the instantiations of a generic lambda.
      bool shouldVisitImplicitCode() const { return true; }

      bool TraverseDecl(Decl* declaration)
      {
        if (declaration == nullptr || _sources.isInSystemHeader(declaration->getLocation()))
        {
          return true;
        }

        auto const outer = std::exchange(_isTemplated, declaration->isTemplated());
        auto const restore = llvm::scope_exit{[&] { _isTemplated = outer; }};
        return RecursiveASTVisitor::TraverseDecl(declaration);
      }

      bool VisitExpr(Expr* expression)
      {
        // Each pack element has its own call or binary operator, even in a single instantiation.
        // Implicit casts and other wrappers at the same location do not vote.
        if (!_isTemplated && isa<CallExpr, BinaryOperator>(expression) && !_findings.contains(expression))
        {
          _places.erase(placeOf(*expression));
        }

        return true;
      }

      bool shouldReport(Finding const& finding) const
      {
        return _places.lookup(placeOf(*finding.expression)) == &finding;
      }

    private:
      SourceManager const& _sources;
      llvm::DenseSet<Expr const*> _findings;
      llvm::DenseMap<SourceLocation, Finding const*> _places;
      bool _isTemplated = false;
    };
  } // namespace

  void reportUnanimous(ClangTidyCheck& check, ASTContext* context, llvm::ArrayRef<Finding> findings)
  {
    if (findings.empty())
    {
      return;
    }

    auto visitor = InstantiationVisitor{findings, context->getSourceManager()};
    visitor.TraverseAST(*context);

    for (auto const& finding : findings)
    {
      if (visitor.shouldReport(finding))
      {
        check.diag(finding.expression->getBeginLoc(), finding.message);
      }
    }
  }
} // namespace clang::tidy::aobus
