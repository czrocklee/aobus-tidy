# Check catalog

Choose the full name in the left column for `Checks` in `.clang-tidy`. Follow it for examples, language requirements, exceptions and configuration. All 37 checks report diagnostics without applying fixes. If you already know which setting you want to change, see the [option index](doc/manual/checks/README.md).

[User manual](doc/manual/README.md) · [Configuration](doc/manual/configuration.md) · [How to read a diagnostic](doc/manual/diagnostics.md)

[Naming](#naming) · [Initialization](#initialization) · [Algorithms](#algorithms) · [Headers](#headers) · [Modernization](#modernization) · [Readability](#readability) · [Portability and threading](#portability-and-threading)

## Naming

| Check | What it asks for |
| --- | --- |
| [`aobus-readability-async-function-naming`](doc/manual/checks/naming/aobus-readability-async-function-naming.md) | Give functions that return tasks a recognizable suffix. |
| [`aobus-readability-bool-function-naming`](doc/manual/checks/naming/aobus-readability-bool-function-naming.md) | Name predicates so the call reads as a question. |
| [`aobus-readability-chrono-naming-convention`](doc/manual/checks/naming/aobus-readability-chrono-naming-convention.md) | Distinguish durations from instants without repeating the unit or concept. |
| [`aobus-readability-identifier-naming-extensions`](doc/manual/checks/naming/aobus-readability-identifier-naming-extensions.md) | Keep struct fields public without a leading underscore, and class fields private or protected with `_camelCase` names. |
| [`aobus-readability-optional-naming-and-usage`](doc/manual/checks/naming/aobus-readability-optional-naming-and-usage.md) | Mark optional values by name and distinguish presence tests from producing a `bool`. |
| [`aobus-readability-pointer-naming-convention`](doc/manual/checks/naming/aobus-readability-pointer-naming-convention.md) | Distinguish managed pointers from raw pointers and avoid Hungarian prefixes. |
| [`aobus-readability-result-naming-convention`](doc/manual/checks/naming/aobus-readability-result-naming-convention.md) | Identify result objects before extracting their value or error. |

## Initialization

| Check | What it asks for |
| --- | --- |
| [`aobus-modernize-braced-initialization`](doc/manual/checks/initialization/aobus-modernize-braced-initialization.md) | Prefer braces when the initialization has the same meaning. |
| [`aobus-modernize-local-initialization-style`](doc/manual/checks/initialization/aobus-modernize-local-initialization-style.md) | Spell primitive types and put construction of many local objects on the right of `=`. |
| [`aobus-modernize-use-ctad`](doc/manual/checks/initialization/aobus-modernize-use-ctad.md) | Deduce class template arguments selectively, keeping primitive choices visible. |
| [`aobus-modernize-use-std-to-array`](doc/manual/checks/initialization/aobus-modernize-use-std-to-array.md) | Deduce an array's extent from its elements. |

## Algorithms

| Check | What it asks for |
| --- | --- |
| [`aobus-modernize-use-starts-with`](doc/manual/checks/algorithm/aobus-modernize-use-starts-with.md) | Express a prefix test directly rather than searching the whole string. |
| [`aobus-modernize-use-ranges-any-of`](doc/manual/checks/algorithm/aobus-modernize-use-ranges-any-of.md) | Use `any_of`, `none_of` or `all_of` when only a predicate's success matters. |
| [`aobus-modernize-use-ranges-contains`](doc/manual/checks/algorithm/aobus-modernize-use-ranges-contains.md) | Use `contains` when only the presence of a value matters. |
| [`aobus-modernize-use-ranges-min-max`](doc/manual/checks/algorithm/aobus-modernize-use-ranges-min-max.md) | Ask for the extreme value, not an iterator to it. |
| [`aobus-modernize-use-ranges-projection`](doc/manual/checks/algorithm/aobus-modernize-use-ranges-projection.md) | Express member access in a ranges algorithm with a member pointer. |
| [`aobus-modernize-use-erase-if`](doc/manual/checks/algorithm/aobus-modernize-use-erase-if.md) | Replace suitable erase-remove statements with `std::erase` or `std::erase_if`. |

## Headers

| Check | What it asks for |
| --- | --- |
| [`aobus-include-convention`](doc/manual/checks/header/aobus-include-convention.md) | Put includes before declarations and choose the intended spelling and delimiters. |
| [`aobus-license-header`](doc/manual/checks/header/aobus-license-header.md) | Begin a nonempty file with an SPDX license identifier. |
| [`aobus-readability-header-function-definition`](doc/manual/checks/header/aobus-readability-header-function-definition.md) | Keep ordinary function bodies in headers to at most one simple statement. |
| [`aobus-strict-forward-declaration`](doc/manual/checks/header/aobus-strict-forward-declaration.md) | Consider a forward declaration after recompiling and comparing the header. |

## Modernization

| Check | What it asks for |
| --- | --- |
| [`aobus-modernize-concrete-final`](doc/manual/checks/modernize/aobus-modernize-concrete-final.md) | Consider `final` on concrete classes with limited visibility. |
| [`aobus-modernize-forbid-trailing-return`](doc/manual/checks/modernize/aobus-modernize-forbid-trailing-return.md) | Put the return type before the function name when possible. |
| [`aobus-modernize-lambda-params`](doc/manual/checks/modernize/aobus-modernize-lambda-params.md) | Omit removable empty lambda parameter lists. |
| [`aobus-modernize-nodiscard-usage`](doc/manual/checks/modernize/aobus-modernize-nodiscard-usage.md) | Reserve `[[nodiscard]]` primarily for types that own cleanup. |
| [`aobus-modernize-use-sized-integer-types`](doc/manual/checks/modernize/aobus-modernize-use-sized-integer-types.md) | Prefer fixed-width integers unless a semantic type or an external contract specifies the type. |

## Readability

| Check | What it asks for |
| --- | --- |
| [`aobus-implicit-bool-conversion-in-init`](doc/manual/checks/readability/aobus-implicit-bool-conversion-in-init.md) | Compare a newly declared pointer or number explicitly in an `if` condition. |
| [`aobus-readability-use-if-init-statement`](doc/manual/checks/readability/aobus-readability-use-if-init-statement.md) | Limit a declaration's scope to the `if` or `switch` that uses it. |
| [`aobus-readability-control-block-spacing`](doc/manual/checks/readability/aobus-readability-control-block-spacing.md) | Separate control blocks with blank lines. |
| [`aobus-readability-member-order`](doc/manual/checks/readability/aobus-readability-member-order.md) | Order access sections public, protected, private where declarations permit. |
| [`aobus-readability-c-api-global-qualification`](doc/manual/checks/readability/aobus-readability-c-api-global-qualification.md) | Use `::` for direct calls to nonstandard global C APIs. |
| [`aobus-readability-std-c-library-qualification`](doc/manual/checks/readability/aobus-readability-std-c-library-qualification.md) | Use the C++ header and `std` lookup for standard C functions. |
| [`aobus-readability-redundant-namespace-qualification`](doc/manual/checks/readability/aobus-readability-redundant-namespace-qualification.md) | Drop namespace qualifiers that do not affect lookup. |
| [`aobus-readability-redundant-using-directive`](doc/manual/checks/readability/aobus-readability-redundant-using-directive.md) | Remove `using namespace` directives that add nothing to lookup. |
| [`aobus-readability-unused-suppression-style`](doc/manual/checks/readability/aobus-readability-unused-suppression-style.md) | Distinguish unused declarations from deliberately discarded results. |

## Portability and threading

| Check | What it asks for |
| --- | --- |
| [`aobus-portability-explicit-path-conversion`](doc/manual/checks/portability/aobus-portability-explicit-path-conversion.md) | Make the encoding explicit when converting between paths and narrow text. |
| [`aobus-threading-policy`](doc/manual/checks/threading/aobus-threading-policy.md) | Review thread ownership, scope-bound locks and uses of `volatile`. |
