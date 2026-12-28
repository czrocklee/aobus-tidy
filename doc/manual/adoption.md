# Adopting Aobus

Start with a convention you already use. To try prefix detection in a C++20 codebase, run [one file in isolation](integration.md#command-line). Check both `text.find("abc") == 0`, which should warn, and `text.find("a\0b", 0, 3) == 0`, which should not. Then run the same file with the rest of your policy enabled.

## Choose one policy for each overlap

Aobus cannot cancel another check's warning or fix. The table covers both the toolchain's strict defaults and the [shared Bazel options](../../options.bzl) that extend them. Loading the plugin alone does not select them.

| Decision | What to review in an existing `.clang-tidy` |
| --- | --- |
| Counted prefix tests | `modernize-use-starts-ends-with` can drop a count that matters with an embedded NUL. Choosing only the [Aobus prefix check](checks/algorithm/aobus-modernize-use-starts-with.md) also gives up upstream suffix suggestions. |
| Erase-remove | `modernize-use-ranges` can drop a conversion imposed by explicit template arguments. The [Aobus erase check](checks/algorithm/aobus-modernize-use-erase-if.md) skips these. Disabling the broader upstream check also removes unrelated ranges suggestions. |
| Empty lambda parameter lists | Choose either `readability-redundant-lambda-parameter-list` or [the Aobus rule](checks/modernize/aobus-modernize-lambda-params.md) to avoid duplicate messages. |
| `[[nodiscard]]` and return syntax | `modernize-use-nodiscard` and `modernize-use-trailing-return-type` can ask for the opposite of [the Aobus style](style-guide.md). Decide which direction you want before enabling either pair. |
| Fields | The [Aobus field policy](checks/naming/aobus-readability-identifier-naming-extensions.md) allows protected class fields. Both `misc-non-private-member-variables-in-classes` and its `cppcoreguidelines-` alias can reject them. The toolchain disables the `misc-` check. The shared options disable its alias and exclude private and protected fields from `readability-identifier-naming` so that LLVM does not suggest `readCount` where Aobus requires `_readCount`. This leaves nonpublic union fields and macro-generated names unchecked by either spelling rule. |
| Names | Keep the case and prefix settings of `readability-identifier-naming` compatible with your field policy. Exempt required names such as `await_ready` and `iter_move` from incompatible rules. |

For instance, this standalone profile keeps one upstream family but removes its broad prefix and ranges suggestions before selecting narrower alternatives:

```yaml
Checks: >-
  -*,
  modernize-use-*,
  -modernize-use-starts-ends-with,
  -modernize-use-ranges,
  aobus-modernize-use-starts-with,
  aobus-modernize-use-erase-if
```

## Move from observation to enforcement

1. **Measure the first run without promoting warnings.** Review a sample of findings from your application and public headers. Test a nearby exception, not just a file that should pass. The [STRICT fixture](../../test/strict.cpp) shows cases the repository's own policy must accept.
2. **Agree on project vocabulary.** Configure task, result and managed pointer types before judging naming warnings. Decide separately whether your team shares the ownership conventions for threads and discarded results. A project can use the algorithm checks without adopting any of the naming policies.
3. **Make a small set required.** For example, add `--warnings-as-errors='aobus-modernize-use-starts-with'` to your CI command. This promotes that check only if it is enabled; a broader `WarningsAsErrors` in the project configuration can still apply. Fix or [document local exceptions](diagnostics.md#suppress-one-deliberate-exception) before expanding the set.
4. **Review upgrades.** Pin a source version. Before changing it, compare diagnostics on the same inputs with the same flags. `aobus-*` automatically selects new checks; an explicit list of check names does not. Read the [compatibility policy](../../README.md#versioning-and-compatibility) before updating a warnings-as-errors build.

[User manual](README.md) · [Configuration](configuration.md) · [CI integration](integration.md#continuous-integration)
