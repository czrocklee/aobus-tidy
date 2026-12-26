# aobus-implicit-bool-conversion-in-init

In C++17 and later, make the test explicit when an `if` declares a variable and uses its value as the condition. This applies to both `if (auto* p = lookup())` and `if (auto* p = lookup(); p)`. LLVM 23.1.3's `readability-implicit-bool-conversion` skips these two forms.

Enable both checks to cover the other common pointer tests. With its default options, the LLVM check reports `if (p)`, `if (!p)` and `if (auto* p = lookup(); !p)`. For a null test, write `p == nullptr`. Enabling only Aobus leaves those tests unchecked.

```yaml
Checks: '-*,readability-implicit-bool-conversion,aobus-implicit-bool-conversion-in-init'
```

Keep the declaration as written. Test pointers and pointers to members with `!= nullptr`. For integers, floating-point numbers and unscoped enums, use `!= 0` when the comparison is built in. A test for `> 0` would also exclude negative values.

Review LLVM 23.1.3's suggested fixes before applying them. Replacing `!value` with `value == 0u` for an enum can call an overloaded operator. For `if constexpr (constexpr int count = 1)`, LLVM can insert the comparison inside the declaration. Write `if constexpr (constexpr int count = 1; count != 0)` instead.

## Examples

```cpp
int* lookup();
int& count();
void report(int);

void before() {
  if (auto* p = lookup()) {
    report(*p);
  }
  if (auto& n = count(); n) {
    n = 0;
  }
}

void after(bool enabled) {
  if (auto* p = lookup(); p != nullptr) {
    report(*p);
  }
  if (auto& n = count(); n != 0) {
    n = 0;
  }
  if (bool ready = enabled) { // Already a bool.
    report(0);
  }
}
```

The semicolon separates the declaration from the comparison without evaluating `lookup()` twice. Keeping `auto&` matters: with `auto`, assigning to `n` would change only a copy.

## When the check stays silent

- The test uses a `bool` or a class conversion such as `explicit operator bool()`. For example, `if (auto opt = lookupOptional())` can test a `std::optional` for a value. A `std::expected` or a handle with a boolean conversion can also be tested directly.
- The condition tests a different variable, negates the variable (`!p`) or already makes a comparison. The check also skips structured binding conditions and declarations in conditions that already follow an init-statement.
- The conversion is known only after template instantiation. A fixed type such as `int` can still trigger the check even if the initializer is dependent.
- The check finds a possible `==` or `!=` overload for an enum or cannot confirm that `value != 0` uses the built-in comparison. A deleted operator can make the comparison invalid. Even a `using namespace` directive in an enclosing namespace can bring in a template that accepts `0` through a converting constructor and makes the comparison ambiguous.
- A declaration in the condition starts in a macro expansion, a macro body supplies the tested name, or a macro uses the same argument to declare and test the variable. A separate test written as a macro argument can still trigger the check.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Moving a declaration into an `if` or `switch`](aobus-readability-use-if-init-statement.md) · [Test cases](../../../../test/readability/aobus-implicit-bool-conversion-in-init/)
