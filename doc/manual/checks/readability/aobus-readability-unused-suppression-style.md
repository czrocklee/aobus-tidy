# aobus-readability-unused-suppression-style

In C++17 and later, mark an intentionally unused declaration with `[[maybe_unused]]` and reserve `std::ignore` for discarding a result. This distinguishes a name kept for other builds from a call made for its side effects. Include `<tuple>` to use `std::ignore`. An unused parameter can also be left unnamed.

## Examples

```cpp
#include <tuple>

int flush();

void before(int mode, int flags) {
  (void)mode;
  std::ignore = flags;
  static_cast<void>(flush());
}

void after([[maybe_unused]] int mode, int) {
  std::ignore = flush();
}

void sample(volatile int& reg) {
  (void)reg; // The read itself matters.
}
```

For a structured binding, put the attribute on the declaration, as in `[[maybe_unused]] auto [x, y] = point;`. Neither `(void)x` nor `std::ignore = x` prompts for an attribute already present.

## When the check stays silent

The check targets standalone statements, including unbraced control-flow bodies. It recognizes `(void)expr`, `static_cast<void>(expr)` and `void(expr)`, and assignments of a bare variable or binding to `std::ignore`. It skips macro expansions and casts inside larger expressions such as `return static_cast<void>(flush());`, where the `void` type can matter.

For a bare name, the declaration must belong to the current function. Naming an outer variable can cause a lambda to capture it or trigger initialization of a `thread_local` object. Lambda init-captures are also exempt.

The check leaves these casts to `void` alone:

- The operand already has type `void`, is an integer literal zero, has a dependent type or contains an unexpanded parameter pack.
- The cast discards a volatile read.
- The operand is a bit-field or a static data member accessed without a visible definition. Assigning to `std::ignore` binds a reference, which can read the bit-field or require a definition of the member.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Test cases](../../../../test/readability/aobus-readability-unused-suppression-style/)
