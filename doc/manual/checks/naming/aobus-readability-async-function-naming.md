# aobus-readability-async-function-naming

End a function name with `Async` when it returns a task by value. The suffix tells callers to expect a task rather than the completed result. The check runs in all C++ modes; the default types, `std::future` and `std::shared_future`, require C++11 or later.

## Examples

```cpp
#include <future>

using Download = std::shared_future<int>;

Download fetch();              // Warning: returns a task by value.
Download fetchAsync();         // Preferred.
Download const& current();     // Borrows an existing task.

template<class T>
T identity(T value) { return value; } // No task-specific contract.
```

`std::future<T> fetch()` fixes the return category even before the template is instantiated. For a deduced return type in a template, the check looks for a task-valued return and evidence in the source of an **active** `return`. That can be a task expression or a call to a known task factory. If the function returns an `auto` local, the check also examines its initializer. A discarded `if constexpr` branch that constructs a task does not make `return value;` in the other branch a task factory.

## When the check stays silent

Returning a reference or pointer to a task does not count. Nor does passing a task to `identity`, calling an arbitrary callable parameter, or finding the task factory only through argument-dependent lookup (ADL).

For a dependent factory call, the selected function must be among the candidates named in the source and all candidates accepting that argument count must return configured task values. If ADL is possible, the check also looks for conflicting namespace functions and hidden friends. It checks argument counts, not full overload resolution, so even an unrelated overload can suppress a warning. The [result naming check](aobus-readability-result-naming-convention.md) uses the same precaution for dependent initializers.

The [shared function name exceptions](aobus-readability-bool-function-naming.md#shared-function-name-exceptions) cover cases such as a task-returning `get_return_object()` method in C++20, system overrides and specializations that keep a primary template's name. C linkage alone is not an exception. A function is reported only once, at its first declaration.

## Options

| Option | Type | Default |
| --- | --- | --- |
| `TaskTypes` | Name list | `std::future;std::shared_future` |
| `Suffix` | String | `Async` |

`TaskTypes` replaces the defaults with a semicolon-separated list of qualified class or class template names. Entries are trimmed and empty entries ignored. Use exact, case-sensitive names without template arguments. A leading `::` is optional and inline namespaces can be omitted. The check follows type aliases in C++ code, but an alias or specialization written in the list does not match the underlying declaration.

`Suffix` is a literal, case-sensitive ending, not a pattern. An empty `Suffix` or `TaskTypes` disables the check.

```yaml
Checks: '-*,aobus-readability-async-function-naming'
CheckOptions:
  aobus-readability-async-function-naming.TaskTypes: 'net::Promise;net::Job'
  aobus-readability-async-function-naming.Suffix: 'Later'
```

If `net::Pending<T>` aliases `net::Promise<T>`, this reports `net::Pending<int> fetchAsync()` and accepts `fetchLater()` with the same return type. `other::Promise<int>` and `std::future<int>` are outside this profile.

[Check index](../../../../CHECKS.md) · [Default examples](../../../../test/naming/aobus-readability-async-function-naming/default.cpp) · [Custom task types](../../../../test/naming/aobus-readability-async-function-naming/custom.cpp)
