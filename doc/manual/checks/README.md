# Option index

These checks have settings of their own. Follow a link for the **full check name**, accepted values, defaults and a `.clang-tidy` example. In `CheckOptions`, prefix each short name with its check name and a dot. For example, `aobus-readability-async-function-naming.Suffix` and `aobus-readability-result-naming-convention.Suffix` are independent.

[All 37 checks](../../../CHECKS.md) · [How to configure a project](../configuration.md) · [User manual](../README.md)

## Names and types

| What do you want to change? | Option names |
| --- | --- |
| [Task types and function suffix](naming/aobus-readability-async-function-naming.md#options) | `TaskTypes`, `Suffix` |
| [Predicate vocabulary and exceptions](naming/aobus-readability-bool-function-naming.md#options) | `Prefixes`, `AllowedNames` |
| [Names for elapsed time and instants](naming/aobus-readability-chrono-naming-convention.md#options) | `DurationNouns`, `TimePointNouns`, `StrongStems`, `GenericSuffixes`, `EventSuffix`, `ShortTimePointNames`, `SamplePrefix`, `ConversionPrefixes` |
| [Optional naming or usage checks alone](naming/aobus-readability-optional-naming-and-usage.md#options) | `OptionalPrefix`, `IgnoredPrefix` |
| [Managed and raw pointer names](naming/aobus-readability-pointer-naming-convention.md#options) | `ManagedPointerTypes`, `ManagedPointerSuffix`, `HungarianPrefixes` |
| [Result types, short names and suffix](naming/aobus-readability-result-naming-convention.md#options) | `ResultTypes`, `ShortName`, `Suffix`, `MemberPrefix` |

## Construction, ownership and lifetime

| What do you want to change? | Option names |
| --- | --- |
| [Templates that should keep explicit arguments](initialization/aobus-modernize-use-ctad.md#options) | `IgnoredTemplates` |
| [Interface and base class naming for `final`](modernize/aobus-modernize-concrete-final.md#options) | `InterfacePrefix`, `BaseSuffix` |
| [Types that may or should carry the nodiscard attribute](modernize/aobus-modernize-nodiscard-usage.md#options) | `AllowedNodiscardTypes`, `RaiiTypes`, `RaiiSuffixes` |
| [When to narrow the scope of a variable](readability/aobus-readability-use-if-init-statement.md#options) | `MaxDeclarationLength`, `RaiiTypes`, `RaiiSuffixes` |
| [Thread and lock policies, `volatile` fields and exceptions](threading/aobus-threading-policy.md#options) | `Rules`, `IgnoredVolatileRecords` |

## Files, layout and library calls

| What do you want to change? | Option names |
| --- | --- |
| [Include spelling and ordering](header/aobus-include-convention.md#options) | `ProjectIncludePrefixes`, `SpellingMap`, `IgnoredIncludes`, `IgnoredIncludeSuffixes` |
| [Required SPDX identifier](header/aobus-license-header.md#options) | `RequiredLicense` |
| [Smart pointers for forward declarations](header/aobus-strict-forward-declaration.md#options) | `CustomSmartPointerNames` |
| [Source exclusions and advice for path conversions](portability/aobus-portability-explicit-path-conversion.md#options) | `SourceRoots`, `ExcludedPathPattern`, `IncludedPathPattern`, `ConstructionAdvice`, `ConversionAdvice` |
| [Macros that introduce test blocks](readability/aobus-readability-control-block-spacing.md#options) | `TestBlockMacros` |
| [Which C library calls should use `std::`](readability/aobus-readability-std-c-library-qualification.md#options) | `CheckedFunctions` |
