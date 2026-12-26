# aobus-modernize-braced-initialization

In C++11 and later, prefer braces to parentheses for constructor calls when they initialize the same object in the same way. Braces make initialization explicit and reject narrowing conversions. From C++20, the check also covers aggregates initialized with parentheses.

## Examples

```cpp
#include <vector>

struct Counter {
  explicit Counter(int start) : value{start} {}
  int value;
};

void example(int start) {
  Counter original(start); // Warns.
  Counter counter{start};

  std::vector<int> filled(3, 7); // Three sevens. Braces would give {3, 7}.
  std::vector<int> copy(filled); // Warns: braces still copy the vector.
  std::vector<int> duplicate{filled};
}
```

The check examines variable definitions, temporaries, non-array `new` expressions and written initializers for members, bases and delegating constructors. It doesn't ask for braces around ordinary scalar variables. Automatic local strings and string views constructed directly from a literal are left to the [local initialization style check](aobus-modernize-local-initialization-style.md).

## When the check stays silent

For a resolved initialization, the check asks Clang to try braces. It keeps parentheses if braces would fail to compile, narrow an argument, select another constructor or conversion, or deduce a different class.

- **Argument order.** Braces evaluate the written arguments left to right. Keep `Pair(mark(1), mark(2))` if the calls can affect one another. Even `Pair(update(n), n)` can give a different second value. The check considers implicit conversions and default arguments, but doesn't try to prove that two user functions are independent. A single call beside an integer literal isn't by itself a reason to keep parentheses. For a C++20 aggregate, parentheses already initialize the elements in order.
- **List constructors.** For a class with a `std::initializer_list` constructor, the check normally leaves nonempty calls alone. It can report a single non-integer argument if the class template arguments aren't being deduced and braces don't turn the argument into a list element. Unlike `copy` above, `std::vector<std::any> copy(other)` needs parentheses: braces can store the entire source vector in one `std::any`.
- **Reference members.** For an aggregate variable, braces can extend the lifetime of a temporary bound to a reference member. Parentheses don't. The check avoids changing that lifetime, even for a nested member.
- **Source locations.** For an aggregate with a member such as `std::source_location where = std::source_location::current();`, `T()` can record the implicit constructor's location while `T{}` records the caller's. The check keeps the parentheses in this case.
- **Macros and templates.** Both parentheses must be written outside macro expansions. A successful instantiation alone doesn't justify changing `T(args)`. For dependent constructor initializers, the check keeps parentheses if inherited constructors are unresolved, as in `using Base<T>::Base;`, or if an instantiation in this translation unit shows that braces wouldn't work the same way. Other instantiations can still narrow an argument.

## When empty braces can leave a member unset

```cpp
struct Inner {
  Inner() {}
  int value;
};
struct Outer { Inner member; };

void example() {
  auto cleared = Outer(); // Zero-initializes the object before Inner() runs.
  auto unset = Outer{};   // Inner() leaves member.value unset.
}
```

The check keeps `Outer()` here. It also accounts for a member initialized by a function returning a class, or by a copy or move that runs a user-provided constructor, even for a nested member. A standard library constructor can have the same problem when the object contains another class, as in `std::pair<Inner, int>`.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [CTAD](aobus-modernize-use-ctad.md) · [Test cases](../../../../test/initialization/aobus-modernize-braced-initialization/default.cpp) · [C++11 example](../../../../test/initialization/aobus-modernize-braced-initialization/since-cxx11.cpp)
