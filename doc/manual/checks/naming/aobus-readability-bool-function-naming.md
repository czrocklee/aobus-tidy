# aobus-readability-bool-function-naming

Give a function returning `bool` a predicate name such as `isReady` so callers can read a condition as a question. The check runs in all C++ modes and covers free functions and methods, including functions with C linkage.

## Examples

```cpp
bool ready();       // Warning: no predicate prefix.
bool isReady();     // Preferred.
bool island();      // Warning: "is" is part of a longer word.
bool isIsland();    // Preferred.
bool empty();       // Allowed by name.
bool const& flag(); // Returns a reference, not a bool value.
```

Aliases of `bool` count. For a function template with a deduced `auto` return type, the check can also establish the result from the body, even before instantiation. It needs at least one return and checks every return, including both branches of `if constexpr` but not the bodies of nested lambdas or local class methods. For example, `return static_cast<bool>(value);` fixes the result. A dependent call can qualify if lookup cannot add candidates through argument-dependent lookup and every candidate returns `bool`.

## When the check stays silent

A generic `return value;` does not become a predicate just because one caller supplies a `bool`. Nor does an unresolved comparison or a call through a generic callable establish a `bool` result. The body-based test does not infer a dependent `decltype(auto)` return. The check reports a function once, at its first declaration.

### Shared function name exceptions

This check, [async function naming](aobus-readability-async-function-naming.md) and [chrono naming](aobus-readability-chrono-naming-convention.md) skip functions without an ordinary identifier, such as operators and lambdas, and declarations in system headers. They also recognize names imposed by a language feature, base class or library. These exceptions apply to **function names**, not to the names of parameters or local variables.

- **Overrides.** An override of a system-header declaration is exempt, even through another override. Overriding a project method alone is not enough. With a dependent base, the checks allow `override` or `final` methods whose override is unresolved and methods that could override a system declaration. If the base is itself a template parameter, any non-static, nontemplate method could do so. An instantiation in the same translation unit can show that no such override occurs.
- **Specializations.** An explicit function specialization keeps the primary template's name. A class template specialization can keep function names from the primary, but a new member name is checked. If the primary is only forward declared, a full class specialization can use any member name; a partial specialization does not get that blanket exemption.
- **Tuple access.** Tuple-style `get<0>` needs a non-type first template parameter and zero required explicit arguments for a member or one for a free function.
- **C++20 iterators.** A non-member `iter_move` must accept one argument of class, enum or potentially suitable dependent type.
- **C++20 coroutines.** The checks recognize coroutine methods by name and accepted arguments, not by a required return type. For example, `bool unhandled_exception()` is exempt, while a `void` return is outside all three checks. Methods callable with no arguments include `await_ready`, `await_resume`, `get_return_object`, `get_return_object_on_allocation_failure`, `initial_suspend`, `final_suspend`, `return_void` and `unhandled_exception`. `return_value`, `yield_value` and `await_transform` must accept one argument. `await_suspend` must be able to take a coroutine handle, including through a template parameter or a converting constructor. Default arguments count, even when an out-of-class definition adds them. A free `await_ready()` is still checked.
- **Character traits.** Static two-parameter `eq`, `lt` and `eq_int_type` qualify in a class with `char_type` or a corresponding traits base.
- **Framework callbacks returning `bool`.** In a `clang::RecursiveASTVisitor` subclass, `Visit…`, `Traverse…`, `WalkUpFrom…`, `dataTraverseStmtPre` and `dataTraverseStmtPost` must match a visitor method's parameters and qualifiers; trailing defaulted parameters may be omitted. For `winrt::implements`, the check recognizes iterator `HasCurrent` and `MoveNext`, vector or vector-view `IndexOf`, map `Insert`, and map or map-view `HasKey` with the corresponding interface and parameter shapes. A matching name alone is not enough.
- **Range access.** The exception for pointer-returning range accessors matters only for [chrono naming](aobus-readability-chrono-naming-convention.md#when-the-check-stays-silent).

## Options

| Option | Type | Default |
| --- | --- | --- |
| `Prefixes` | Name list | `is;was;has;can;should;supports;needs;matches;accepts;covers;try;contains;startsWith;endsWith;allows;must` |
| `AllowedNames` | Name list | `empty;compare_exchange_strong;compare_exchange_weak` |

Both lists use semicolons and replace their defaults. Entries are trimmed, empty entries are ignored and patterns are not expanded. If one list is empty, only the other list can accept a name. Clearing both disables this check.

- `Prefixes` matches the entire name or a prefix followed by an uppercase letter, a digit or `_`. Only the initial letter can be capitalized: `is`, `IsReady`, `is2D` and `is_ready` pass, but `ISReady` does not.
- `AllowedNames` matches exact, case-sensitive, unqualified names. Use it for fixed symbols such as an `extern "C"` entry point.

```yaml
Checks: '-*,aobus-readability-bool-function-naming'
CheckOptions:
  aobus-readability-bool-function-naming.Prefixes: 'will;does'
  aobus-readability-bool-function-naming.AllowedNames: 'ready;empty;plugin_init'
```

This accepts `ready()`, `plugin_init()` and `doesRead()`, but now reports `isReady()`.

[Check index](../../../../CHECKS.md) · [Default examples](../../../../test/naming/aobus-readability-bool-function-naming/default.cpp) · [Custom policy and callback examples](../../../../test/naming/aobus-readability-bool-function-naming/custom.cpp)
