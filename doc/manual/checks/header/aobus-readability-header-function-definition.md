# aobus-readability-header-function-definition

Keep ordinary function bodies in headers short so readers can see the interface without reading the implementation. In any C++ mode, the check allows an empty body or one simple statement. It does not run in C.

Analyze the header **as the main file**. Specify `-x c++-header` if the compile command would otherwise select C. A header filter on a source file does not enable this check for the headers it includes.

By default, the check recognizes `.h`, `.hh`, `.hpp` and `.hxx`, but not `.inc`, `.inl`, `.ipp` or `.tpp`. It matches the main file's extension against clang-tidy's global [`HeaderFileExtensions`](../../integration.md#headers) list, ignoring case even for custom extensions.

## Examples

In `counter.h`, `next` has two statements even though they fit on one line:

```cpp
struct Counter {
  int value = 0;
  int next() { ++value; return value; } // Warning
  int current() const { return value; } // One return statement is fine.
};
```

Leave the declaration in `counter.h` and move the implementation to `counter.cpp`:

```cpp
// counter.h
struct Counter {
  int value = 0;
  int next();
  int current() const { return value; }
};
```

```cpp
// counter.cpp
#include "counter.h"

int Counter::next() {
  ++value;
  return value;
}
```

If the function is local to a translation unit, the warning asks you to simplify its body in the header instead. For example, each translation unit that calls a namespace-scope `static` function needs its own definition. Moving just the definition to a `.cpp` file leaves other callers without one. Giving the function external linkage instead would also change its behavior if it counts calls in a local `static` variable: the callers would now share one counter. Methods of a class in an anonymous namespace are local too. In contrast, a `static` member function of `Counter` can be defined in `counter.cpp` just like `next`.

A simple statement can be a declaration, an expression, a `return` or a `co_return`, even across several lines. A single `if`, loop or `try` block does not qualify. Neither does a statement containing a lambda, a nested function definition or a GNU statement expression. For example, `return [] { return 1; }();` triggers a warning in an ordinary `int` function.

## When the check stays silent

The check skips definitions that need to remain visible or cannot easily move:

- Function templates, definitions in dependent contexts and member specializations inside a class template. An explicit specialization outside such a context can still be reported.
- `constexpr`, `consteval` and `always_inline` functions, and functions with a deduced `auto` or `decltype(auto)` return type. An explicit trailing return type such as `auto next() -> int` is not deduced.
- Lambda call operators, methods of local classes and methods in unnamed classes without a typedef name.
- Implicit, deleted and explicitly defaulted functions.

The function name must expand in the main header, outside system headers. A macro invocation there can trigger a warning. An `inline` or `extern "C"` function is still checked. When moving an ordinary `inline` function to a source file, do not leave an `inline` declaration in the header: callers would still need the definition. An accepted body still has to obey the C++ one-definition rule.

## Options

This check has no options. Set `HeaderFileExtensions` at the top level of `.clang-tidy`, not under `CheckOptions`, to replace the defaults. An empty list (`[]`) selects nothing. An empty entry (`''`) matches a trailing dot, not a filename without a dot.

[Check index](../../../../CHECKS.md) · [Header fixture](../../../../test/header/aobus-readability-header-function-definition.h) · [Forward declarations](../header/aobus-strict-forward-declaration.md)
