# Reading diagnostics

Start with the file, line and check name. For example, on a C++20 `std::string_view`, `return name.find("test") == 0;` can produce:

```text
src/read.cpp:12:10: warning: use starts_with() member instead of find == 0 [aobus-modernize-use-starts-with]
```

Look up [`aobus-modernize-use-starts-with`](checks/algorithm/aobus-modernize-use-starts-with.md) in the [catalog](../../CHECKS.md). With warnings promoted to errors you may see `error:` and `,-warnings-as-errors` inside the brackets. Use the check name, not the diagnostic text, in your configuration.

## Decide what to do

1. **Does this project want the convention?** A preference for `isReady()` over `ready()` is a policy choice. Change the [predicate vocabulary](checks/naming/aobus-readability-bool-function-naming.md#options) if the same legitimate name keeps coming up. A local suppression on every declaration usually means the policy needs attention.
2. **Does the check have the right context?** Confirm the language mode, include paths, feature flags and selected overload. A template may be used with other types in another translation unit. A [forward declaration](checks/header/aobus-strict-forward-declaration.md) that works for the header under inspection can break a caller relying on a transitive include.
3. **What does the suggestion promise?** For the prefix test, verify the start position and string length before changing it. For a [thread owner](checks/threading/aobus-threading-policy.md), first decide who requests stop and where joining may block. A design suggestion can require changes beyond the highlighted line.
4. **Check the result.** Edit the code yourself, rerun the same command and run the affected tests. Aobus offers no fix-its. Other enabled checks may still modify files if you pass `--fix`.

## Suppress one deliberate exception

Use the narrowest clang-tidy suppression and explain why. The check name in parentheses must immediately follow `NOLINT` or `NOLINTNEXTLINE`.

```cpp
// The device specification requires a volatile access here.
// NOLINTNEXTLINE(aobus-threading-policy)
volatile unsigned int deviceRegister;
```

This suppresses only `aobus-threading-policy` on the next line. A width or naming check can still report the declaration. To suppress a diagnostic on the same line, use a trailing `// NOLINT(aobus-threading-policy)`. For a file or subsystem with many hardware accesses, [omit `Volatile` from `Rules`](checks/threading/aobus-threading-policy.md#options) instead.

A suppression comment controls the linter. It is unrelated to [marking a declaration unused or explicitly discarding a result](checks/readability/aobus-readability-unused-suppression-style.md).

## Report an inapplicable suggestion

If a name is fixed by a protocol, or a suggested expression changes behavior, reduce the code to a compilable example. Keep the check name, configuration, language mode and relevant declarations. Show a neighboring case where you *would* expect a warning. See [what to include in a report](../../CONTRIBUTING.md).

[User manual](README.md) · [Troubleshooting](troubleshooting.md)
