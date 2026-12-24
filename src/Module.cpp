// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "modernize/BracedInitializationCheck.h"
#include "modernize/ConcreteFinalCheck.h"
#include "modernize/ForbidTrailingReturnCheck.h"
#include "modernize/LambdaParamsCheck.h"
#include "modernize/LocalInitializationStyleCheck.h"
#include "modernize/NodiscardUsageCheck.h"
#include "modernize/UseCtadCheck.h"
#include "modernize/UseEraseIfCheck.h"
#include "modernize/UseRangesAnyOfCheck.h"
#include "modernize/UseRangesContainsCheck.h"
#include "modernize/UseRangesMinMaxCheck.h"
#include "modernize/UseRangesProjectionCheck.h"
#include "modernize/UseSizedIntegerTypesCheck.h"
#include "modernize/UseStartsWithCheck.h"
#include "modernize/UseStdToArrayCheck.h"
#include "naming/AsyncFunctionNamingCheck.h"
#include "naming/BoolFunctionNamingCheck.h"
#include "naming/ChronoNamingConventionCheck.h"
#include "naming/IdentifierNamingExtensionsCheck.h"
#include "naming/OptionalNamingAndUsageCheck.h"
#include "naming/PointerNamingConventionCheck.h"
#include "naming/ResultNamingConventionCheck.h"
#include "policy/ExplicitPathConversionCheck.h"
#include "policy/IncludeConventionCheck.h"
#include "policy/SpdxLicenseHeaderCheck.h"
#include "policy/StrictForwardDeclarationCheck.h"
#include "policy/ThreadingPolicyCheck.h"
#include "readability/CApiGlobalQualificationCheck.h"
#include "readability/ControlBlockSpacingCheck.h"
#include "readability/HeaderFunctionDefinitionCheck.h"
#include "readability/ImplicitBoolConversionInInitCheck.h"
#include "readability/MemberOrderCheck.h"
#include "readability/RedundantNamespaceQualificationCheck.h"
#include "readability/RedundantUsingDirectiveCheck.h"
#include "readability/StdCLibraryQualificationCheck.h"
#include "readability/UnusedSuppressionStyleCheck.h"
#include "readability/UseIfInitStatementCheck.h"

#include <clang-tidy/ClangTidyModule.h>

namespace clang::tidy::aobus
{
  namespace
  {
    class AobusTidyModule final : public ClangTidyModule
    {
    public:
      void addCheckFactories(ClangTidyCheckFactories& factories) override
      {
        factories.registerCheck<AsyncFunctionNamingCheck>("aobus-readability-async-function-naming");
        factories.registerCheck<BoolFunctionNamingCheck>("aobus-readability-bool-function-naming");
        factories.registerCheck<BracedInitializationCheck>("aobus-modernize-braced-initialization");
        factories.registerCheck<CApiGlobalQualificationCheck>("aobus-readability-c-api-global-qualification");
        factories.registerCheck<ChronoNamingConventionCheck>("aobus-readability-chrono-naming-convention");
        factories.registerCheck<ConcreteFinalCheck>("aobus-modernize-concrete-final");
        factories.registerCheck<ControlBlockSpacingCheck>("aobus-readability-control-block-spacing");
        factories.registerCheck<ExplicitPathConversionCheck>("aobus-portability-explicit-path-conversion");
        factories.registerCheck<ForbidTrailingReturnCheck>("aobus-modernize-forbid-trailing-return");
        factories.registerCheck<HeaderFunctionDefinitionCheck>("aobus-readability-header-function-definition");
        factories.registerCheck<IdentifierNamingExtensionsCheck>("aobus-readability-identifier-naming-extensions");
        factories.registerCheck<ImplicitBoolConversionInInitCheck>("aobus-implicit-bool-conversion-in-init");
        factories.registerCheck<IncludeConventionCheck>("aobus-include-convention");
        factories.registerCheck<LambdaParamsCheck>("aobus-modernize-lambda-params");
        factories.registerCheck<LocalInitializationStyleCheck>("aobus-modernize-local-initialization-style");
        factories.registerCheck<MemberOrderCheck>("aobus-readability-member-order");
        factories.registerCheck<NodiscardUsageCheck>("aobus-modernize-nodiscard-usage");
        factories.registerCheck<OptionalNamingAndUsageCheck>("aobus-readability-optional-naming-and-usage");
        factories.registerCheck<PointerNamingConventionCheck>("aobus-readability-pointer-naming-convention");
        factories.registerCheck<RedundantNamespaceQualificationCheck>(
          "aobus-readability-redundant-namespace-qualification");
        factories.registerCheck<RedundantUsingDirectiveCheck>("aobus-readability-redundant-using-directive");
        factories.registerCheck<ResultNamingConventionCheck>("aobus-readability-result-naming-convention");
        factories.registerCheck<SpdxLicenseHeaderCheck>("aobus-license-header");
        factories.registerCheck<StdCLibraryQualificationCheck>("aobus-readability-std-c-library-qualification");
        factories.registerCheck<StrictForwardDeclarationCheck>("aobus-strict-forward-declaration");
        factories.registerCheck<ThreadingPolicyCheck>("aobus-threading-policy");
        factories.registerCheck<UnusedSuppressionStyleCheck>("aobus-readability-unused-suppression-style");
        factories.registerCheck<UseCtadCheck>("aobus-modernize-use-ctad");
        factories.registerCheck<UseEraseIfCheck>("aobus-modernize-use-erase-if");
        factories.registerCheck<UseIfInitStatementCheck>("aobus-readability-use-if-init-statement");
        factories.registerCheck<UseRangesAnyOfCheck>("aobus-modernize-use-ranges-any-of");
        factories.registerCheck<UseRangesContainsCheck>("aobus-modernize-use-ranges-contains");
        factories.registerCheck<UseRangesMinMaxCheck>("aobus-modernize-use-ranges-min-max");
        factories.registerCheck<UseRangesProjectionCheck>("aobus-modernize-use-ranges-projection");
        factories.registerCheck<UseSizedIntegerTypesCheck>("aobus-modernize-use-sized-integer-types");
        factories.registerCheck<UseStartsWithCheck>("aobus-modernize-use-starts-with");
        factories.registerCheck<UseStdToArrayCheck>("aobus-modernize-use-std-to-array");
      }
    };

    ClangTidyModuleRegistry::Add<AobusTidyModule> const kRegistration{"aobus-tidy", "Aobus C++ checks"};
  } // namespace
} // namespace clang::tidy::aobus
