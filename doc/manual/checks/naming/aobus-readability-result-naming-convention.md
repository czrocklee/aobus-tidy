# aobus-readability-result-naming-convention

Name a result `res` or give it a descriptive name ending in `Res` so readers can distinguish the result object from its success value. The check covers variables, parameters, fields and structured bindings, including references. It runs in all C++ modes; the default `std::expected` requires a C++23 library, and structured bindings require C++17.

## Examples

```cpp
#include <expected>

using Reply = std::expected<int, int>;

void before(Reply const& value);  // Warning: a reference still denotes a result.
void after(Reply const& readRes); // Preferred.

struct Cache {
  Reply result;   // Warning: not the short name.
  Reply res;      // Preferred.
  Reply saveRes;  // Describes the operation.
  Reply* latest;  // A pointer, not a result.
};
```

For private class fields, use `_res` or `_saveRes`. Neither `Res` nor `_Res` names an operation. This check alone also accepts `_res` on a local or parameter. In STRICT, [the field naming check](aobus-readability-identifier-naming-extensions.md) governs class and struct prefixes, `readability-identifier-naming` governs local and parameter spelling, and `bugprone-reserved-identifier` checks reserved names.

## When the check stays silent

The check follows aliases but does not search inside pointers, containers or other wrappers. It skips unnamed declarations, names expanded from macros and implicit declarations such as a coroutine's parameter copies. Function names are not checked, even when the function returns a result.

A template spelling `std::expected<T, Error>` or constructing one in an `auto` initializer already identifies a result. A generic `T` or a copy of a generic parameter does not, even if a caller supplies a result.

For an `auto` initializer that calls a dependent function, the check can use an instantiation if the selected function was visible in the source and every candidate accepting that argument count returns a configured result, including by reference. A call through an arbitrary callable parameter or a function found only by argument-dependent lookup (ADL) is not enough. When ADL is possible, conflicting namespace functions or hidden friends can silence the check. As in [async function naming](aobus-readability-async-function-naming.md), the check filters by argument count rather than full overload resolution, so even an unrelated overload can have this effect.

## Options

| Option | Type | Default |
| --- | --- | --- |
| `ResultTypes` | Name list | `std::expected` |
| `ShortName` | String | `res` |
| `Suffix` | String | `Res` |
| `MemberPrefix` | String | `_` |

`ResultTypes` replaces the defaults. Separate qualified class or class template names with semicolons. Entries are trimmed and empty entries ignored. A leading `::` is optional and inline namespaces can be omitted. Name the underlying declaration, not a type alias or a specialization such as `std::expected<int, int>`; those spellings do not match.

All names are literal and case-sensitive. Clearing `ResultTypes`, `ShortName` or `Suffix` disables the check. The check tries the original spelling and then the name with all trailing underscores removed. This lets `saveRes_` pass in isolation while still allowing a configured name or suffix to include an underscore.

- `ShortName` matches the whole name, optionally preceded by one `MemberPrefix`. An empty prefix leaves only the unprefixed short form.
- `Suffix` must follow a nonempty stem. The `MemberPrefix` alone does not count as a stem. The check does not otherwise enforce the stem's spelling.

```yaml
Checks: '-*,aobus-readability-result-naming-convention'
CheckOptions:
  aobus-readability-result-naming-convention.ResultTypes: 'net::Outcome;net::Status'
  aobus-readability-result-naming-convention.ShortName: 'out'
  aobus-readability-result-naming-convention.Suffix: 'Outcome'
  aobus-readability-result-naming-convention.MemberPrefix: 'm_'
```

This accepts `net::Status out`, `net::Status m_out` and `net::Outcome<int> readOutcome`. It reports `net::Status Outcome`, `net::Status m_Outcome` and `net::Status m_m_out`. It no longer checks `std::expected`.

[Check index](../../../../CHECKS.md) · [Default examples](../../../../test/naming/aobus-readability-result-naming-convention/default.cpp) · [Custom result types](../../../../test/naming/aobus-readability-result-naming-convention/custom.cpp) · [Class and struct field prefixes](aobus-readability-identifier-naming-extensions.md)
