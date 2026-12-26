# aobus-modernize-local-initialization-style

In C++17 and later, spell out primitive types and initialize them with `=`. For many automatic locals of class type, use `auto` and put the type on the initializer instead. This makes the type visible without repeating it and distinguishes construction from a call to a factory.

## Examples

```cpp
#include <string_view>
#include <vector>

enum class Mode { read, write };

void example(int offset) {
  auto limit = 10; // Warns.
  int count{10};   // Warns.
  int size = 10;
  auto end = size + offset; // Computed expression: no warning.

  std::vector<int> filled(3, 7); // Warns, but keep the parentheses.
  auto values = std::vector<int>(3, 7);

  constexpr std::string_view label{"read"}; // Warns.
  constexpr auto name = std::string_view{"read"};

  Mode selected{Mode::read}; // Warns: prefer auto selected = Mode::read;
}
```

## Primitive variables

Only the primitive rules also apply to namespace variables, static data members, static locals and `thread_local` variables.

- **Spell out the type** when `auto` deduces an arithmetic type from a numeric, character or boolean literal, including a signed literal, or a functional cast such as `int(value)` or `int{value}`. This isn't a ban on `auto` for arithmetic results. Calls, compound expressions and `static_cast<int>(value)` don't trigger this rule.
- **Use `=`** for explicitly typed arithmetic values, pointers, pointers to members, references and `std::nullptr_t`. For example, prefer `int& ref = count;` to `int& ref(count);`. The `=` is initialization, not a later assignment. The check skips type-dependent initializers and cases that need direct initialization, such as an explicit conversion operator or a reference binding to a constructed temporary.

  For example, `bool flag(nullptr);` is valid, but `bool flag = nullptr;` is not. To initialize a flag to false, write `bool flag = false;`.

## Automatic locals

For a class or struct, prefer `auto item = Item{value};`. The check preserves `const` and `constexpr`. It suggests `Type(...)` instead when appropriate under the [braced initialization rules](aobus-modernize-braced-initialization.md). In the example, `std::vector<int>{3, 7}` would create two elements rather than three copies of `7`. If two constructor arguments can affect one another, the check can still suggest moving the type to the right: `Pair p(update(n), n);` becomes `auto p = Pair(update(n), n);`, not `auto p = Pair{update(n), n};`.

For `std::string_view`, put the type on the initializer as in the example above. No literal suffix or `using` directive is needed.

For an owning `std::string` constructed from a literal, use `"text"s` with `<string>` and `using namespace std::string_literals;`. The check skips the suffix if the literal contains a NUL: `std::string("a\0b")` has one character, but `"a\0b"s` has three. It also skips the suffix for a macro-supplied literal, a constructor with a count or another explicit argument, custom traits or a custom allocator. These cases can still get an ordinary `auto` suggestion.

`Mode::read` already has type `Mode`, so use it directly rather than writing `Mode(Mode::read)`. Both `auto selected = Mode::read;` and `Mode selected = Mode::read;` are accepted. For other braced enum locals, move the type to the initializer: `auto mode = Mode{0};`.

## When the check stays silent

The check skips parameters, exception variables, built-in arrays, range-loop variables and lambda captures. It doesn't infer a rule from a particular template instantiation. A known type such as `std::vector<T>` can still be checked in a template.

For class locals, the check doesn't recommend `auto` when:

- The declaration has several declarators, the variable is `volatile`, or the type is unnamed or hidden by a variable or function.
- The initializer refers to the variable itself, even in `decltype`, or moving the declared type after `=` would hide an unqualified name. For example, `Value Value{1};` can't become `auto Value = Value{1};`.
- Direct initialization could select a different constructor or conversion function, including an `explicit` one excluded by copy-initialization.
- The original braces can keep a temporary alive for a reference member, even through several levels of omitted braces. In a template, an lvalue alone doesn't rule out a temporary: binding a `short` to `T const&` creates one when `T` is `int`. A same-type lvalue can still get an `auto` suggestion. If a nested brace list initializes a member of unknown type, the check does not assume that the member holds its elements by value.
- Adding braces would clear previously uninitialized storage, as in `std::array<std::byte, 4096> buffer;`.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [CTAD](aobus-modernize-use-ctad.md) · [Test cases](../../../../test/initialization/aobus-modernize-local-initialization-style/default.cpp) · [C++17 example](../../../../test/initialization/aobus-modernize-local-initialization-style/since-cxx17.cpp)
