# The Aobus style

These are the author's preferences for modern C++. Each can be adopted separately. The examples focus on the decision at hand; they are not a request to enable every check.

## Give the reader information the type alone cannot provide

Read the call first. In `if (cache.isReady())`, the name tells you that the function asks a question. In `auto job = fetchAsync();`, the suffix tells you that the result is a task. `ready()` and `fetch()` are legal C++; the [predicate](checks/naming/aobus-readability-bool-function-naming.md) and [task](checks/naming/aobus-readability-async-function-naming.md) rules choose a consistent vocabulary. Don't rename a protocol callback to make it fit.

A name should also distinguish a value from the step needed to get it. With the default vocabulary, use `optLimit` for an optional and `readRes` for a result that may contain an error. In a condition, `if (optLimit)` asks whether the optional is engaged, not whether the stored number is nonzero. Use `optLimit.has_value()` to produce an actual `bool`.

Keep that vocabulary when the value becomes a field. A public struct exposes `optLimit` and `readRes`; a class stores `_optLimit` and `_readRes`. The [optional](checks/naming/aobus-readability-optional-naming-and-usage.md) and [result](checks/naming/aobus-readability-result-naming-convention.md) checks look for the meaningful part of the name. The [field check](checks/naming/aobus-readability-identifier-naming-extensions.md) decides where the underscore belongs.

For time, name the quantity rather than its representation. A request has a `timeout` (how long) and a `deadline` (until when). A duration stored in milliseconds can later use a different period; reserve a name like `timeoutMs` for the numeric count. See [chrono naming](checks/naming/aobus-readability-chrono-naming-convention.md).

## Choose integers by meaning or width

Use `std::size_t` for a size such as the result of `sizeof` and `std::ptrdiff_t` for the difference between two pointers into the same array. When the width matters, spell it out. The [integer check](checks/modernize/aobus-modernize-use-sized-integer-types.md) also prefers fixed-width names for ordinary locals and loop counters. The fact that `unsigned long` and `std::size_t` are the same type on one target does not tell you whether a bit mask represents a size.

## Make construction visible once

```cpp
#include <vector>

void allocate() {
  int count = 3;
  auto filled = std::vector<int>(count, 7);
  auto elements = std::vector<int>{3, 7};
}
```

Spell the type of a simple number. For a constructed object, putting the type beside its arguments avoids repeating it. This is not a blanket preference for deduction: `int` in `std::vector<int>` records an element type the reader might otherwise have to infer.

Prefer braces **when the choice is stylistic**. Here parentheses construct three copies of `7`; braces give the two elements `3` and `7`. Keep the distinction. The [local initialization](checks/initialization/aobus-modernize-local-initialization-style.md), [braces](checks/initialization/aobus-modernize-braced-initialization.md) and [CTAD](checks/initialization/aobus-modernize-use-ctad.md) checks answer different parts of this decision.

## Say what you need from an algorithm

Prefer a ranges algorithm when it names what a loop computes. For example, if a loop returns `false` at the first invalid row and `true` after the last row, write `std::ranges::all_of(rows, &Row::valid)`. Pass the whole range rather than a pair of iterators when you need every row. The [member pointer](checks/algorithm/aobus-modernize-use-ranges-projection.md) is the predicate here. In `std::ranges::sort(rows, {}, &Row::rank)` it is a projection: it picks the value to compare.

Use `std::ranges::any_of(items, expired)` for “does any item match?” Keep `find_if` if the caller needs the matching iterator. In C++23, `std::ranges::contains(items, key)` expresses presence without counting matches.

Changing the question can change the work. A count might exhaust a stream; `contains` can stop at its first match. Even on a container, a predicate with side effects deserves review. See [predicate searches](checks/algorithm/aobus-modernize-use-ranges-any-of.md) and [membership tests](checks/algorithm/aobus-modernize-use-ranges-contains.md).

## Expect callers to use results

Using a returned value is the normal case. Repeating `[[nodiscard]]` on every function adds little information under that convention. When ignoring a non-void result is deliberate, show the decision at the call site:

```cpp
#include <tuple>

bool tryFlush();

void bestEffortShutdown() {
  std::ignore = tryFlush(); // No retry is possible during shutdown.
}
```

This is a convention, **not an automatic check of every discarded result**. Neither `-Wunused-result` nor this plugin makes every function `[[nodiscard]]`. Removing an existing attribute may remove a compiler warning. If your project relies on those warnings, leave the [attribute policy](checks/modernize/aobus-modernize-nodiscard-usage.md) off.

A guard type is different. Discarding a temporary guard may release a lock at the end of the statement, before the code it should protect. Marking the **owner type** covers every factory that returns it by value. A borrowed reference does not transfer ownership. For standard library locks, which you cannot annotate yourself, STRICT [checks the call site](configuration.md#check-discarded-locks-at-the-call-site) instead. See also [intentional discards](checks/readability/aobus-readability-unused-suppression-style.md).

## Make scope match responsibility

A value needed only by one `if` or `switch` often belongs in its init-statement. A declaration already in the condition needs no narrower scope. Write `if (auto optUser = findUser())` to test an optional for presence. For a raw pointer, write `if (auto* user = lookup(); user != nullptr)` to [make the comparison explicit](checks/readability/aobus-implicit-bool-conversion-in-init.md).

A lock may be needed long after its last textual use. Before shortening a scope, ask when the destructor should run. Likewise, a thread that the current scope starts and joins is a candidate for `std::jthread`; one returned by an external factory may have a fixed type. Review [init-statements](checks/readability/aobus-readability-use-if-init-statement.md) and [thread ownership](checks/threading/aobus-threading-policy.md) together.

## Separate hardware access from thread synchronization

A `volatile` stop flag does not synchronize a worker with the thread asking it to stop. Use an atomic flag or protect the shared state with a lock. A memory-mapped device register is a different case: the platform may require `volatile` accesses. Use [the register type exception](checks/threading/aobus-threading-policy.md#options) to keep checking ordinary application code.

## Put the interface first without changing it

Use a `struct` for public data and a `class` for encapsulated state. Under the [Aobus field naming policy](checks/naming/aobus-readability-identifier-naming-extensions.md), a struct exposes `count`, while a class keeps `_count` private or protected. Both can have methods, including private helpers. Changing the keyword alone also changes default member and base access, so review the interface before switching.

List public operations before implementation details when declarations allow it. Do not move a member past a dependency or reorder fields merely to align access labels: construction follows declaration order. For a header that stores only `Item*`, consider forward-declaring `Item`, but keep an include that also supplies a needed definition, configuration or startup registration. The [member order](checks/readability/aobus-readability-member-order.md) and [header](../../CHECKS.md#headers) checks reflect those boundaries.

[User manual](README.md) · [Check catalog](../../CHECKS.md) · [Choosing a starting set](adoption.md)
