// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "check/algorithm/UseEraseIfCheck.h"
#include "check/algorithm/UseRangesAnyOfCheck.h"
#include "check/algorithm/UseRangesContainsCheck.h"
#include "check/algorithm/UseRangesMinMaxCheck.h"
#include "check/algorithm/UseRangesProjectionCheck.h"
#include "check/algorithm/UseStartsWithCheck.h"
#include "check/header/HeaderFunctionDefinitionCheck.h"
#include "check/header/IncludeConventionCheck.h"
#include "check/header/SpdxLicenseHeaderCheck.h"
#include "check/header/forward-declaration/StrictForwardDeclarationCheck.h"
#include "check/initialization/BracedInitializationCheck.h"
#include "check/initialization/LocalInitializationStyleCheck.h"
#include "check/initialization/UseCtadCheck.h"
#include "check/initialization/UseStdToArrayCheck.h"
#include "check/modernize/ConcreteFinalCheck.h"
#include "check/modernize/ForbidTrailingReturnCheck.h"
#include "check/modernize/LambdaParamsCheck.h"
#include "check/modernize/NodiscardUsageCheck.h"
#include "check/modernize/UseSizedIntegerTypesCheck.h"
#include "check/naming/AsyncFunctionNamingCheck.h"
#include "check/naming/BoolFunctionNamingCheck.h"
#include "check/naming/ChronoNamingConventionCheck.h"
#include "check/naming/IdentifierNamingExtensionsCheck.h"
#include "check/naming/OptionalNamingAndUsageCheck.h"
#include "check/naming/PointerNamingConventionCheck.h"
#include "check/naming/ResultNamingConventionCheck.h"
#include "check/portability/ExplicitPathConversionCheck.h"
#include "check/readability/CApiGlobalQualificationCheck.h"
#include "check/readability/ControlBlockSpacingCheck.h"
#include "check/readability/ImplicitBoolConversionInInitCheck.h"
#include "check/readability/MemberOrderCheck.h"
#include "check/readability/RedundantNamespaceQualificationCheck.h"
#include "check/readability/RedundantUsingDirectiveCheck.h"
#include "check/readability/StdCLibraryQualificationCheck.h"
#include "check/readability/UnusedSuppressionStyleCheck.h"
#include "check/readability/UseIfInitStatementCheck.h"
#include "check/threading/ThreadingPolicyCheck.h"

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
