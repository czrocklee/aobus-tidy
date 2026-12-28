# aobus-threading-policy

Choose which threading conventions to enforce. The three rules review thread ownership, locks that never change state and declarations that use `volatile`. They start in different language modes.

## Examples

```cpp
#include <atomic>
#include <mutex>
#include <thread>

volatile bool ready = false;      // Volatile (C++11): not a synchronization mechanism
std::atomic<bool> done{false};    // Atomic reads and writes

void update(std::mutex& mutex) {
  std::unique_lock lock{mutex};   // ScopedLock (C++17): never used again
  // Update the protected state.
}

void run(void (*work)(), std::thread (*start)()) {
  std::thread local{work};        // Jthread (C++20): review who owns the join
  local.join();
  auto external = start();        // The factory fixes the type
  external.join();
}
```

### Jthread (C++20)

Consider `std::jthread` for a `std::thread` variable or field outside `main`, including threads held by value in arrays, tuples, variants and [other recognized containers](../../../../src/analysis/ValueTypes.cpp). A joinable `jthread` requests stop and joins on destruction. It can block. If you now join before the end of the scope, moving the join to the destructor can change which resources the worker can still access.

A `jthread` also passes a `std::stop_token` if the callable accepts one. That can select a different overload or add an argument to a generic lambda. Review the callable and the object's lifetime before changing the type.

### ScopedLock (C++17)

Use `std::scoped_lock lock{mutex};` for `update` above. It expresses acquisition for the whole scope. Keep `std::unique_lock` when you need deferred locking, early unlock, ownership transfer or a condition variable.

### Volatile (C++11)

`volatile` does not synchronize threads. If one thread sets a flag and another reads it, use `std::atomic` or protect the state with a lock. The warning identifies a declaration, not a data race: the check does not determine whether the object is shared.

The rule checks variables and non-static data members with **top-level `volatile`**, including arrays of volatile elements. It warns on `int* volatile slot` because the pointer itself is volatile. It does not warn on `volatile int* addr` or `volatile int& reg` because only the pointed-to or referenced object is volatile.

A by-value parameter such as `void send(volatile int);` triggers the warning, but a parameter that appears only in a function type, as in `using Callback = void (*)(volatile int);`, does not.

```cpp
struct Worker {
  volatile bool stop;         // Warns
  volatile int* input;        // Only the pointed-to int is volatile
  int* volatile next;         // Warns: the pointer itself is volatile
};

namespace device {
struct Registers {
  volatile unsigned data[4];  // Warns by default
};
}
```

Memory-mapped I/O can require volatile accesses. Follow the device specification rather than replacing those accesses with atomics. [Suppress a single declaration](../../diagnostics.md#suppress-one-deliberate-exception) with `// NOLINT(aobus-threading-policy)` on its line, or list register types in [`IgnoredVolatileRecords`](#options).

## When the check stays silent

All three rules skip macro-generated declarations and declarations in system headers. They report on the original declarations, not on each template instantiation.

- **Jthread** skips a local or parameter whose type an interface fixes. Examples include receiving an existing thread through a function pointer or `std::function`, passing or returning it, or exchanging ownership with a fixed object through a move, `swap` or an address. The check follows elements, iterators and pointers and recognizes explicit `std::get<std::thread>`. Fields and globals can still receive design warnings even if changing them requires changing other code.
- If `pool[0]` calls a user-defined `operator[]` returning `std::thread&`, `worker.swap(pool[0])` cannot use a `std::jthread` while that interface stays the same. The check does not assume that a user-defined operator would change with its caller. A local `std::vector<std::thread>` and a worker that swaps with one of its elements, on the other hand, can change together.
- For a local thread the check skips a callable that can accept the extra token or for which it cannot decide. It consults `std::is_invocable` when possible and inspects parameters in templates. An ordinary `std::bind` result ignores unused extra arguments, so it can still trigger a warning; custom placeholders or nested bind expressions can change that decision.
- For a callable such as `&T::run`, the check requires at least one resolved instantiation in this translation unit. It skips the suggestion if any of them uses an overloaded `&` or a variadic function. Check instantiations in other translation units before changing a template.
- **ScopedLock** requires a local `unique_lock` constructed directly from one mutex and never referenced afterward. Even a possible mention in skipped preprocessor code can prevent a warning.
- **Volatile** exempts `std::atomic`, `std::atomic_flag`, `std::atomic_ref` and `sig_atomic_t` (for signal handlers), including aliases and arrays of those types. It skips unnamed bit-fields.

For a signal flag, the check follows aliases, including `std::type_identity_t`, back to a system header's `::sig_atomic_t` or `std::sig_atomic_t` declaration. An unrelated alias with the same name does not qualify. If a type transformation loses that declaration, the resulting integer type alone is not enough for an exemption.

## Options

| Option | Type | Default |
| --- | --- | --- |
| `Rules` | Semicolon-separated rule names | `Jthread;ScopedLock;Volatile` |
| `IgnoredVolatileRecords` | Semicolon-separated qualified record names | `''` |

`IgnoredVolatileRecords` exempts only volatile non-static fields declared directly in a listed class, struct or union. It does not exempt fields of nested or derived classes, static data members, local variables in methods or objects of the listed type. It does not affect **Jthread** or **ScopedLock**.

```yaml
Checks: '-*,aobus-threading-policy'
CheckOptions:
  aobus-threading-policy.IgnoredVolatileRecords: 'device::Registers;device::Bank'
```

This silences `data` above but not `Worker::stop`, `Worker::next` or fields of `app::Registers`. The list is empty by default. Use literal, case-sensitive declaration names. A leading `::` is optional and inline namespaces may be omitted. `Registers` names the global record, not a record in an unnamed namespace. For a class template use `device::Bank`, not `device::Bank<int>`. Aliases, namespace names and wildcard patterns do not select records.

To turn off **Volatile** entirely, omit it from `Rules`. Use any subset of the three case-sensitive rule names. The list replaces the defaults. An empty string selects no rules. An unknown name produces a configuration diagnostic. Selecting a rule does not override its language requirement.

```yaml
Checks: '-*,aobus-threading-policy'
CheckOptions:
  aobus-threading-policy.Rules: 'Jthread;ScopedLock'
```

In C++20 this reports the lock and the local thread in the example, but not `ready`. In C++17 only the lock is reported.

[Check index](../../../../CHECKS.md) · [Resource ownership](../modernize/aobus-modernize-nodiscard-usage.md) · [Tests](../../../../test/threading/aobus-threading-policy/)
