// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "Instantiations.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/DeclBase.h>
#include <clang/AST/Expr.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Basic/SourceLocation.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/ADT/ScopeExit.h>
#include <llvm/ADT/SmallPtrSet.h>

#include <utility>
#include <vector>

namespace clang::tidy::aobus
{
  namespace
  {
    // Compares the declarations that have code at the place of a finding with the ones that have a finding there.
    //
    // RecursiveASTVisitor customization points intentionally shadow its CRTP defaults.
    class InstantiationVisitor final : public RecursiveASTVisitor<InstantiationVisitor>
    {
    public:
      InstantiationVisitor(std::vector<Finding> const& findings, SourceManager const& sources)
        : _sources{sources}
      {
        for (auto const& finding : findings)
        {
          _findings.insert(finding.expression);
          _places.try_emplace(finding.expression->getExprLoc());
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

        auto const* outer = std::exchange(_declaration, declaration);
        auto const restore = llvm::scope_exit{[&] { _declaration = outer; }};
        return RecursiveASTVisitor::TraverseDecl(declaration);
      }

      bool VisitExpr(Expr* expression)
      {
        if (auto const place = _places.find(expression->getExprLoc()); place != _places.end())
        {
          auto& [all, agreeing] = place->second;

          if (_findings.contains(expression))
          {
            agreeing.insert(_declaration);
          }

          // Only an instantiation tells what the code of a template does.
          if (!_declaration->isTemplated())
          {
            all.insert(_declaration);
          }
        }

        return true;
      }

      bool isUnanimous(Finding const& finding) const
      {
        auto const& [all, agreeing] = _places.at(finding.expression->getExprLoc());
        return llvm::all_of(all, [&](Decl const* declaration) { return agreeing.contains(declaration); });
      }

    private:
      struct Place final
      {
        llvm::SmallPtrSet<Decl const*, 2> all;
        llvm::SmallPtrSet<Decl const*, 2> agreeing;
      };

      SourceManager const& _sources;
      llvm::DenseSet<Expr const*> _findings;
      llvm::DenseMap<SourceLocation, Place> _places;
      Decl const* _declaration = nullptr;
    };
  } // namespace

  void reportUnanimous(std::vector<Finding> const& findings,
                       ASTContext& context,
                       llvm::function_ref<void(Finding const&)> report)
  {
    if (findings.empty())
    {
      return;
    }

    auto visitor = InstantiationVisitor{findings, context.getSourceManager()};
    visitor.TraverseAST(context);

    for (auto const& finding : findings)
    {
      if (visitor.isUnanimous(finding))
      {
        report(finding);
      }
    }
  }
} // namespace clang::tidy::aobus
