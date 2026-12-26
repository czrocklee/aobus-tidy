# Designing and reviewing checks

Aobus reflects its author's taste in modern C++. Some checks suggest newer idioms. Others express preferences about names, layout or API design. They report diagnostics without rewriting code.

**Does the preference apply here?** Both `ready()` and `isReady()` can be clear and correct. If your project prefers `ready()`, configure or disable the naming check. If the check asks you to rename a coroutine's `await_ready()`, that's a false positive: the language requires that name.

Prefer missing a marginal case to repeatedly warning where the rule does not apply. In this repository [self-lint](../../README.md#check-the-plugin-itself) treats warnings as errors, so a false positive can force a needless change or a `NOLINT` on every occurrence.

## Decide what deserves a warning

Start with the [policy the project enabled](../../CHECKS.md). State what it prefers and when, then find the closest example where that preference no longer applies. The difference tells you what the check needs to know.

| Decision | Worth a warning | Stay silent |
| --- | --- | --- |
| Who joins a thread? | A local `std::thread` runs a no-argument function and is joined just before scope exit. Ask whether the scope should own the join. | An external API takes ownership of a `std::thread`. The local type follows that contract. |
| Is this a prefix test? | For `std::string_view`, prefer `text.starts_with("abc")` to `text.find("abc") == 0`. It names the operation directly. | `text.find("a\0b", 0, 3) == 0` counts all three characters. `starts_with("a\0b")` tests only the first. |
| Who chose this name? | A project-defined `bool ready()` is subject to the configured predicate names. | The compiler looks up `await_ready()` by name. The author cannot rename it to fit a convention. |

Judge a policy on its own terms. For example, Aobus expects callers to use results by default and prefers an explicit discard such as `std::ignore = read();` when intentional. Repeating `[[nodiscard]]` on every function adds little information under that convention. Marking a guard **type** can call attention to a discarded temporary that releases its resource immediately. This is a design convention, not a compiler guarantee: enabling `-Wunused-result` does not make every function `[[nodiscard]]`.

## Match the advice to the evidence

A design warning can name an alternative without promising a drop-in fix. Explain what the author needs to reconsider. A joinable `std::jthread` requests stop and joins on destruction, so the author needs to review the thread's lifetime. For a local thread, check whether passing a `stop_token` could change what the callable does, even through a generic lambda. Stay silent if you cannot tell.

When the advice assumes the change preserves behavior, check that assumption. For example, a `starts_with` suggestion depends on both expressions testing the same prefix. A cast that selects an overload, a declaration that keeps a reference alive or a header that registers an object at startup can explain the original code. Suppress the recommendation when its premise fails. Adding “consider” to an inapplicable suggestion does not make it useful.

## Review the filters

- Identify the case each filter protects. Keep the filter even if it takes substantial analysis. Before widening it, check that a nearby case covered by the policy still warns.
- Require evidence that the preference applies. One instantiation does not establish a generic naming contract. If the advice depends on a fact Clang cannot establish, leave that case alone.
- Run the check on its own, then with the project's other enabled checks. Can the author satisfy them together without changing an external contract? Does another check still recommend something this one deliberately ruled out?
- [Test both sides](../../CONTRIBUTING.md#add-a-test) with the smallest difference that changes the decision. For a false positive, explain why the rule does not apply. For misleading wording, show what the evidence supports instead. A failed mechanical edit alone does not disprove a design concern.
