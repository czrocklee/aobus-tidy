# aobus-modernize-use-starts-with

In C++20 and later, prefer `s.starts_with(key)` to `s.find(key) == 0`. A prefix test states which part of the string matters and need not search the rest. For `!= 0`, use `!s.starts_with(key)`. Either operand order works.

## Examples

```cpp
#include <string_view>

bool isOption(std::string_view s) {
  return s.find("--", 0, 2) == 0;  // Before
}

bool isOptionDirect(std::string_view s) {
  return s.starts_with("--");     // After
}

// Keep the count: the two tests disagree.
static_assert(!(std::string_view{"a"}.find("a\0b", 0, 3) == 0));
static_assert(std::string_view{"a"}.starts_with("a\0b"));
```

The counted search reads all three code units. The pointer overload of `starts_with` stops at the first NUL and tests only `"a"`.

LLVM 23.1.3's `modernize-use-starts-ends-with` suggests that change even for this example. If you prefer the narrower rule, disable the upstream check for the same code. Loading the plugin does not suppress another check's fixes. You also lose upstream suggestions such as suffix tests, which this check does not cover.

## When the check stays silent

- The receiver must be a `std::basic_string` or `std::basic_string_view` with `std::char_traits`, accessed directly or through a pointer. Custom traits can change how length is measured. A derived class can inherit `find` but hide `starts_with`.
- Custom class arguments and bare braced lists can select different overloads. For example, `s.find({3, 'x'})` can construct a string, but `starts_with` has no corresponding string parameter. An explicitly constructed `std::string(3, 'x')` is eligible.
- The comparison must be with an integer literal zero. The search position can be omitted or provably zero, as in `0 != s.find("abc", 2 - 2)`. An explicit count requires a string literal with no embedded NUL and a count equal to its full length, excluding the terminator. The check must be able to evaluate the position and count without side effects and get the same answers in ordinary and constant evaluation.
- In a template, `view.find("ab", 0, 2) == 0` on a `std::string_view` qualifies: the definition already establishes the position and length. Changing `2` to a template parameter `Count` does not qualify, even if the only caller supplies `2`.
- If the call only resolves at instantiation, `s.find(key) == 0` can qualify, but `s.find(key, 0) == 0` cannot. Every instantiation in the translation unit, including each element of a pack expansion, must support the same recommendation. Review other accepted types before changing generic code.
- A comparison passed as one macro argument, such as `CHECK(s.find(key) == 0)`, is examined. A comparison completed by the macro body is not.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Test fixture](../../../../test/algorithm/aobus-modernize-use-starts-with.cpp)
