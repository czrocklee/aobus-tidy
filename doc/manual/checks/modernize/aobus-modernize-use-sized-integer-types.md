# aobus-modernize-use-sized-integer-types

In C++11 and later, prefer integer types that state their width. A field declared `unsigned short` leaves the reader to infer its width from the target. The check examines signed and unsigned spellings of `short`, `int`, `long` and `long long` in variables, parameters, fields, return types and explicit casts. Local variables and loop counters are included. The check looks through qualifiers, pointers (including member pointers), references and arrays.

## Examples

```cpp
#include <cstdint>

struct OldHeader {
  unsigned short length;  // Before: 16 bits on this target.
};
struct Header {
  std::uint16_t length;   // After: the format requires exactly 16 bits.
};

extern "C" void read_sample(long* out);
void sample() {
  long value = 0;         // Keep: read_sample needs a long*.
  read_sample(&value);
}
```

## Choosing a replacement

Check the intended range and the targets you support before changing a type. The suggestion uses the **current target's width**: an `int` can prompt for `std::int32_t` on x86-64 but `std::int16_t` on AVR. The exact-width types in `<cstdint>` are available only where the implementation supports them.

Equal widths do not imply identical types. The diagnostic notes when the suggested type differs. For example, `std::int64_t` is typically `long` on x86-64 Linux but `long long` on x64 Windows. Replacing `long long` with `std::int64_t` can change overload resolution, template specializations and the format specifier a call needs.

For `long` and `unsigned long`, the check asks you to review C API compatibility rather than naming a replacement. This applies to both declarations and casts. Even if `unsigned long` is identical to `std::size_t` on your target, a cast to `unsigned long` does not tell you that the value represents a size.

The check accepts types that describe the value's purpose, such as `std::size_t` and `std::ptrdiff_t` from `<cstddef>` or `std::intptr_t` and `std::uintptr_t` from `<cstdint>` where available.

## When the check stays silent

- The integer is hidden behind a type alias, appears as a template argument or belongs to a function pointer type, including its named parameters. The check skips macro-spelled types, system headers and declarations produced by template instantiation.
- The signature belongs to `main`, a function with C linkage, an overriding method or a method marked `override` or `final`. A virtual function in a base class can still be reported. Variables with C linkage are exempt too.
- The declaration is a literal operator parameter or the required `int` parameter of postfix `++` or `--`. These exceptions do not exempt the return type. Signature exceptions do not extend to local declarations or casts in the body.
- In Objective-C++, the check skips Objective-C method signatures. It considers an instance variable only if it is private, declared in the main file and the class implementation is visible.

### Declarations tied to a C interface

Passing a variable or field, its address or an array element to a direct `extern "C"` call anywhere in the translation unit exempts its declaration. **A cast at the call site is still checked.** The check exempts both the parameters and the return type of a callback passed to C. You can pass a named function or a lambda directly, first store it in a variable, or return it from a factory. In `install(makeCallback(key))`, the callback must match the C interface, but the factory's `key` parameter need not. The check also recognizes a lambda converted to a function pointer with unary `+`.

The exemption follows pointer and reference connections through initializers, assignments, arguments and returns. It covers pointers copied from C function parameters and addresses of variables with C linkage. When a conditional expression selects a pointer or reference, the check follows both alternatives. For example, `send(first ? &left : &right)` exempts `left` and `right`, not `first`.

Given `extern "C" long* borrow();`, both `long* p = borrow();` and `long& entry = *borrow();` must keep the pointee type. The check still reports `long copy = *borrow();` because a copy by value need not keep that type.

The exemption covers all declarators that share a type specifier: in `long left, right;`, passing `&left` to C also exempts `right`. When a function definition is visible, the check can match an exempt parameter to its redeclarations by position. It cannot see uses in other translation units.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Target-specific examples](../../../../test/modernize/aobus-modernize-use-sized-integer-types/scenario.txt) · [Test cases](../../../../test/modernize/aobus-modernize-use-sized-integer-types/)
