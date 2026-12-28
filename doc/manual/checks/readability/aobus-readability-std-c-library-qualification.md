# aobus-readability-std-c-library-qualification

Prefer `std::` and the corresponding C++ header for direct calls to C standard library functions. This makes the library explicit without relying on a C++ header to expose the same name at global scope. The check runs in all C++ language modes but only recommends names available in `std` in the selected standard.

## Examples

```cpp
#include <string.h> // Global names used before the change.
#include <cstring>  // std::strlen and std::strerror.

std::size_t before(char const* text) {
  return ::strlen(text); // Reported even with a leading ::.
}

std::size_t after(char const* text) {
  return std::strlen(text);
}

std::size_t imported(char const* text) {
  using std::strlen;
  return strlen(text); // Already found through std.
}

char const* describe(int code) {
  return strerror(code); // Prefer std::strerror(code) by default.
}
```

After converting the global calls, only `<cstring>` is needed here. The check also covers C++ overloads that headers such as `<stdlib.h>` bring into global scope, for example `::abs(double)`.

## Which names qualify?

The check uses [Clang's C and C++ library indexes with a few exceptions](../../../../src/check/readability/CalleeQualification.cpp). It pairs headers such as `<string.h>` and `<cstring>` rather than assuming that namesakes such as C's `call_once` and `std::call_once` are the same function. The recognized set can vary with Clang.

- C++98 already supports `std::strlen`. C99 additions such as `round` and `isblank` need C++11, as do `quick_exit` and `at_quick_exit`.
- `aligned_alloc` and `timespec_get` need C++17.
- `c8rtomb` and `mbrtoc8` need C++20.

MSVC's `<cstdlib>` and `<cuchar>` do not provide `std::aligned_alloc`, `std::c8rtomb` or `std::mbrtoc8`. On MSVC targets, the check recommends these names only when it can verify that the qualified call selects the same function.

The [global C API check](aobus-readability-c-api-global-qualification.md) never requests `::` for a recognized name, even when the language mode or `CheckedFunctions` excludes it here.

## When the check stays silent

- Lookup already finds the function through `std`, including a namespace alias or an explicit `using std::abs;`. This lets generic code call `abs(value)` and still use argument-dependent lookup. Inside a `std::hash` specialization, unqualified `memcpy` can already find `std::memcpy`; the [redundant namespace check](aobus-readability-redundant-namespace-qualification.md) can even flag `std::` there.
- A namespace or type hides the standard namespace. For example, inside `app`, `std::strlen` can name `app::std::strlen`. Use `::std::strlen` to refer to the standard library there.
- Qualifying the call would change overload resolution or make it ambiguous. For example, where `::sqrt(1.0f)` calls the `double` version but `std::sqrt(1.0f)` selects the `float` version, the check makes no suggestion. The overloads visible globally depend on the library.
- The call is indirect, appears in a system header or has a macro-spelled callee. A declaration or definition of the function anywhere in the main file also excludes it.

When the C++ header is missing or a call depends on template arguments, Clang may not be able to compare both calls. The check can still recommend `std::` for a function with C linkage, but looks for possible overload changes, especially for math functions, `abs` and `div`. A matching global C++ function name in a system header alone is not enough. For unqualified dependent calls, a competing namespace function or hidden friend can also prevent a suggestion.

## Options

| Option | Type | Default |
| --- | --- | --- |
| `CheckedFunctions` | Name list | `''` |

Use a semicolon-separated list of exact, case-sensitive, unqualified function names. Surrounding whitespace and empty entries are ignored. An empty list checks every recognized name. A nonempty list replaces that selection; it cannot add functions. Unrecognized entries such as `std::strlen` produce a configuration diagnostic. Valid entries still apply, but a list containing only unrecognized names matches nothing.

```yaml
Checks: '-*,aobus-readability-std-c-library-qualification'
CheckOptions:
  aobus-readability-std-c-library-qualification.CheckedFunctions: 'memcpy;strlen'
```

This profile still reports `::strlen(text)` above but no longer reports `strerror(code)`.

[Check index](../../../../CHECKS.md) · [Test cases](../../../../test/readability/aobus-readability-std-c-library-qualification/default.cpp) · [Custom selection](../../../../test/readability/aobus-readability-std-c-library-qualification/custom.cpp) · [Overload and lookup scenarios](../../../../test/readability/aobus-readability-std-c-library-qualification/scenario.txt)
