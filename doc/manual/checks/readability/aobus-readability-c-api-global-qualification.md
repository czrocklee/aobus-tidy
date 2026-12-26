# aobus-readability-c-api-global-qualification

Use a leading `::` for direct calls to external global functions with C linkage. It tells readers that the call targets the global API, not a function in the surrounding namespace. This check applies in all C++ language modes. Standard C library names follow a separate `std::` policy.

## Examples

Suppose `transport.h` declares `extern "C" void send_message();` at global scope. A project header counts just as a system header does.

```cpp
#include "transport.h"

extern "C" void notify_local();

void before() {
  send_message();   // Reported, as is (send_message)().
}

void after() {
  ::send_message();
  notify_local();   // Declared in this file, not treated as external.
}
```

If `namespace app` imports this function with `using ::send_message;`, the [redundant namespace check](aobus-readability-redundant-namespace-qualification.md) can flag `app::send_message()` inside `app`. Use `::send_message()` rather than dropping the qualifier entirely. The namespace check leaves a leading `::` alone.

## When the check stays silent

- A [recognized standard C library name](aobus-readability-std-c-library-qualification.md) such as `printf` never triggers this check. That holds even if the standard library check is disabled, its `CheckedFunctions` list omits the name, or the language mode is too old for the `std::` version.
- The call is already qualified, indirect, or names a compiler intrinsic. The check also skips macro-spelled callees, calls in system headers and functions with **any** declaration or definition in the main file, even after the call.
- When the call does not depend on a template argument's type, Clang must find an equivalent call with `::`. For example, a `using` declaration may import a function before a better global overload is declared. Adding `::` could then select that later overload.

In a template, qualification disables argument-dependent lookup. The check skips a type-dependent call if it finds a competing namespace function or hidden friend with the same name, even if that function may not be viable. If it finds no competitor, it can still report a call where each type-dependent argument is a pointer or an address expression passed to a `void*` or `void const*` parameter. For example, it can flag `send_bytes(&data)` for a header declaring `extern "C" void send_bytes(void const*);`. Review possible argument types in other translation units before changing generic code.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Test cases](../../../../test/readability/aobus-readability-c-api-global-qualification/default.cpp) · [Template and intrinsic scenarios](../../../../test/readability/aobus-readability-c-api-global-qualification/scenario.txt)
