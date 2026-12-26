# aobus-readability-optional-naming-and-usage

Mark `std::optional` values with an `opt` prefix and test a named optional directly in conditions. Use `has_value()` when you need a `bool` value instead. Both forms test whether a value is present, not whether the contained value is true. Standard `std::optional` requires C++17 or later.

## Examples

```cpp
#include <optional>

std::optional<int> lookup();
void setLimit(int);
void recordPresence(bool);

void before(std::optional<int> limit) { // Warning: missing opt.
  if (limit.has_value())                // Prefer the optional itself.
    setLimit(*limit);
  recordPresence(static_cast<bool>(limit)); // Prefer has_value() for a bool.
}

void after(std::optional<int> optLimit) {
  if (optLimit)
    setLimit(*optLimit);
  recordPresence(optLimit.has_value());
}

bool available() {
  return lookup().has_value(); // A temporary, and the caller needs a bool.
}
```

An optional's conversion to `bool` is explicit. `if (optLimit)` works, but `bool present = optLimit;` does not. Use `bool present = optLimit.has_value();` instead of a cast or `!!optLimit`. The check recognizes `static_cast<bool>`, C-style casts, `bool(...)` and `bool{...}`, even on temporaries.

## When the check stays silent

**Names.** The prefix rule covers variables, parameters and fields, including aliases. It skips unnamed parameters, references, structured bindings, C++26 placeholders and names expanded from macros. With the default `IgnoredPrefix`, a single `_` also passes in earlier C++ modes. Uses of a reference or binding can still be checked. A template must identify an optional in the source, for example `std::optional<T> opt` or `auto opt = std::optional<T>{input}`. Instantiating a generic `T` with an optional is not enough.

**Presence tests.** The check suggests removing `has_value()` on named optionals and fields in `if`, loop and `?:` conditions and with built-in `!`, `&&` or `||`. It leaves `lookup().has_value()` alone, as well as calls that supply a `bool` for storage, a return or a function argument. It does not turn `!!opt.has_value()` into `!!opt`. Neither `if (optLimit == std::nullopt)` nor `if (optLimit != std::nullopt)` triggers a warning.

A user-defined logical operator could change the meaning of a test. The check keeps `has_value()` when the operator is overloaded or a matching overload in any namespace or class in the translation unit could accept the optional. This includes inherited operators. For example, `opt.has_value() && 0` cannot safely become `opt && 0` if `operator&&(Opt, char const*)` accepts the optional: `0` is a null pointer constant, unlike an `int` variable. The check can still recommend `has_value()` instead of a cast. In a template it also skips `!!opt` if `!` could be overloaded.

Tests written by a macro body are skipped. A `has_value()` call in a macro argument can be reported if the expansion tests it, but not if another use of that argument needs a `bool`.

## Options

| Option | Type | Default |
| --- | --- | --- |
| `OptionalPrefix` | String | `opt` |
| `IgnoredPrefix` | String | `_` |

Both options take a single literal string, not a pattern or a list. This check alone accepts `_optUser` even for a local or parameter. In STRICT, [the field naming check](aobus-readability-identifier-naming-extensions.md) governs class and struct prefixes, `readability-identifier-naming` governs local and parameter spelling, and `bugprone-reserved-identifier` checks reserved names.

- `IgnoredPrefix` is case-sensitive. The check skips at most one copy, or none if the option is empty. It also allows a leading `k` followed by a non-lowercase character, regardless of `const`. The ignored prefix can come before or after `k`, not both. With the defaults, `kOptKey` and `k_opt_key` pass; `k_`, `__optUser` and `_k_opt_key` do not.
- `OptionalPrefix` must start the remaining name as a whole word, ignoring case. It can stand alone, end before a nonletter or end at a camel-case boundary. `opt`, `opt2`, `opt_key`, `OPT_KEY` and `OPTLevel` pass; `options`, `OPTIONS` and `koptKey` do not. A prefix ending in a nonletter needs no further boundary. Set this option to `''` to disable naming checks while keeping the usage rules.

```yaml
Checks: '-*,aobus-readability-optional-naming-and-usage'
CheckOptions:
  aobus-readability-optional-naming-and-usage.OptionalPrefix: 'maybe'
  aobus-readability-optional-naming-and-usage.IgnoredPrefix: 'm_'
```

This accepts `m_maybeCount` and `m_MaybeTotal`, but reports `m_`, `m_m_MaybeTotal` and `m_optCount`. If you change `IgnoredPrefix` to `m`, both `maybeCount` and `mmaybeCount` pass: the check tries the optional word before skipping the prefix. Neither option changes the preferred presence tests.

[Check index](../../../../CHECKS.md) · [Default examples](../../../../test/naming/aobus-readability-optional-naming-and-usage/default.cpp) · [Custom prefixes](../../../../test/naming/aobus-readability-optional-naming-and-usage/custom.cpp) · [Operator examples](../../../../test/naming/aobus-readability-optional-naming-and-usage/scenario.txt) · [Class and struct field prefixes](aobus-readability-identifier-naming-extensions.md)
