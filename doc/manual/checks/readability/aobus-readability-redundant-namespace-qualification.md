# aobus-readability-redundant-namespace-qualification

Omit a namespace prefix that repeats the current or an enclosing scope when the shorter name still finds the same declaration. This keeps the part that tells readers where to look. The check covers names in expressions and types in all C++ language modes, and concepts from C++20 onward.

## Examples

```cpp
namespace app {
struct State {};
State make();

namespace detail {
struct Token {};
}

struct Before {
  app::State state;
  app::detail::Token token;
};

struct After {
  State state;
  detail::Token token; // Only app:: was redundant.
};

namespace detail {
struct State {};
app::State parent;          // State alone means detail::State.
app::detail::Token current; // Prefer Token here.
}
}

app::State app::make() {
  return State(); // No need for app::State here.
}
```

The check looks up the **first name left** after removing the prefix. In `app::detail::Token`, shortening to `detail::Token` requires `detail` to keep its meaning, even if it is a namespace alias. The same rule applies to `app::Outer::Inner` and the type `Outer`.

Lookup scope can change partway through a declaration. The definition of `app::make` at global scope needs `app::` in its leading return type, but not in its body.

## When the check stays silent

- The prefix begins with global `::` or a type, names an unrelated namespace, or starts in a macro expansion or system header. A `using namespace` directive alone does not make another namespace an enclosing scope.
- A nearer declaration could hide the shortened name. Examples include function or template parameters, lambda captures, members and inherited names. A dependent base or an active `using namespace` directive that could add a competing name can also prevent a warning.
- Removing the prefix would leave `typename` or `template` without a required qualifier, or could introduce a new class in a declaration such as `friend class app::Inspector;` in a nested namespace.

Removing the last qualifier from a call can enable argument-dependent lookup. For an ordinary call such as `app::log(42)` inside `app`, the check can suggest `log(42)`. It skips full removal for dependent calls, explicit template arguments and arguments such as class objects, enums or pointers to classes. It considers arguments as written, before implicit conversions, and ignores default arguments. Fundamental types and pointers, references or arrays of them have no associated namespaces. A remaining qualifier as in `detail::log(item)`, or parentheses around the callee as in `(log)(item)`, still suppresses argument-dependent lookup.

## How the qualification checks interact

The [global C API check](aobus-readability-c-api-global-qualification.md) can request `::send_message()`; this check never removes that `::`. The [standard C library check](aobus-readability-std-c-library-qualification.md) normally prefers `std::memcpy`. Inside a `std::hash` specialization, however, lookup can already find `memcpy` through `std`. In that scope this check can report `std::memcpy` and the library check accepts `memcpy`.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Redundant using directives](aobus-readability-redundant-using-directive.md) · [Test cases](../../../../test/readability/aobus-readability-redundant-namespace-qualification.cpp)
