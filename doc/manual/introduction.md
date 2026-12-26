# What Aobus recommends

Aobus adds checks to clang-tidy. Some express a preference for a modern library operation. Others choose a vocabulary for names, a layout for declarations or a way to express ownership. You can enable just one. Loading the plugin doesn't adopt the author's `.clang-tidy` file.

Consider three boolean functions:

```cpp
bool ready();              // Aobus prefers isReady().
bool isReady();            // Matches the default predicate vocabulary.
struct Awaiter {
  bool await_ready() const; // The coroutine protocol chooses the name.
};
```

`ready()` is legal, and another team might prefer it. The [predicate check](checks/naming/aobus-readability-bool-function-naming.md) makes a style choice. If your project uses `ready` consistently, add it to `AllowedNames` or leave the check off. In C++20, asking you to rename the coroutine callback would be a false positive: the author cannot choose that name freely.

## What a diagnostic means

A **specific suggestion** can rely on two forms doing the same thing. For example, use `text.starts_with("abc")` for `text.find("abc") == 0`. But a counted search for three bytes, `"a\0b"`, cannot simply drop the count. The [prefix check](checks/algorithm/aobus-modernize-use-starts-with.md) leaves that case alone.

A **design suggestion** asks you to review a choice. Switching a thread-owning field from `std::thread` to `std::jthread` can involve changing an API and reviewing shutdown order. The [threading check](checks/threading/aobus-threading-policy.md) does not promise that substituting the type is enough.

Aobus never applies either kind of change. Other checks enabled in the same clang-tidy run can still offer fixes. A quiet run is not a correctness guarantee: many checks deliberately skip cases where the source doesn't establish that the preference applies.

[User manual](README.md) · [Try a check](getting-started.md) · [Explore the style](style-guide.md)
