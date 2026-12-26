# aobus-modernize-lambda-params

In C++23 and later, omit an empty lambda parameter list when it adds no information. C++23 allows the shorter form even before `mutable`, `noexcept` or a trailing return type. The check stays off in earlier modes, even for `[]() {}`.

## Examples

```cpp
auto oldCounter = [n = 0]() mutable { return ++n; };  // Before
auto counter = [n = 0] mutable { return ++n; };       // After

auto read = [] noexcept -> int { return 42; };
auto variadic = [](...) {};                          // Not an empty list.
template<class T>
auto reset = []() requires (sizeof(T) > 1) {};        // Keep () before trailing requires.
```

The check reports both `()` and `(void)`. A comment inside the parentheses, as in `[](/* none */) {}`, does not prevent a warning. A constraint on the lambda's **template parameters** can precede a removable list: `[]<class T> requires (sizeof(T) > 1) () {}` becomes `[]<class T> requires (sizeof(T) > 1) {}`.

## When the check stays silent

- The lambda takes parameters, accepts `...` or has a trailing `requires` clause.
- An attribute follows the list before the body or return type. Removing `()` could move the attribute from the function type to the call operator. An attribute written before the list does not by itself prevent a warning.
- A macro supplies the lambda introducer, parentheses or parameter text, or the list contains a preprocessor directive. A parameter macro that expands to nothing today could supply a parameter in another build. The check also skips unfamiliar tokens after the list, such as a macro that could expand to an attribute.
- The lambda is in a system header or a template instantiation. The template's own source can still be reported.

Clang-tidy's `readability-redundant-lambda-parameter-list` overlaps this check. Enable just one to avoid duplicate diagnostics.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Trailing return types](aobus-modernize-forbid-trailing-return.md) · [Test cases](../../../../test/modernize/aobus-modernize-lambda-params.cpp)
