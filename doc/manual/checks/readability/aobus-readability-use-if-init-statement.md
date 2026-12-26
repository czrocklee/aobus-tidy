# aobus-readability-use-if-init-statement

In C++17 and later, move a local declaration into the immediately following `if` or `switch` when only that statement needs it. This limits the name's scope to its uses.

## Examples

```cpp
int count();
void report(int);

void before() {
  int n = count();
  if (n > 0) {
    report(n);
  }
}

void after() {
  if (int n = count(); n > 0) {
    report(n);
  }
}

int reused() {
  int n = count();
  if (n > 0) {
    report(n);
  }
  return n; // Keep n in scope here.
}
```

The declaration can also be a structured binding, as in `if (auto [x, y] = point; x > 0) return y;`. A `switch` can use the same form: `switch (int key = read_key(); key)`.

A declaration in the condition, such as `if (auto* p = lookup())`, already has the desired scope. The [implicit bool conversion check](aobus-implicit-bool-conversion-in-init.md) handles whether to compare `p` explicitly.

## When the check stays silent

- The declaration must be a single initialized automatic local on one line, within the length limit. The check skips `constexpr` variables, references, dependent types, recognized resources, objects with nontrivial destruction and variables with a `cleanup` attribute.
- The next statement must use the variable or a binding and have neither an init-statement nor a condition variable. `if constexpr` can qualify, but `if consteval` has no init-statement. The check skips macro-generated declarations and control statements and does not infer a move from template instantiations.
- A later use, a lambda capture or a jump into the statement can prevent the move. A statement such as `[[assume(n > 0)]];` still needs `n` in scope. In C++26, `sizeof...(rest)` after the statement still needs the binding pack from `auto [first, ...rest] = input;`. Moving the declaration could make `rest` name an outer pack instead.
- A redeclaration in the outermost scope of a branch can also prevent the move, even for an unused binding name. The check also considers conditional directives between the declaration and statement, names in skipped preprocessor branches and later macro arguments. For example, `assert(n)` and `TRACE(n)` can need `n` even if assertions or logging are disabled in the current build. This also applies when `TRACE` is an alias for another macro.

If another statement follows in the same block, the object would die earlier. A later statement might use a saved address without naming the object. The check then requires value reads, such as `rect.first.x > 0`. Taking the address of `rect.first` or passing it by reference prevents the move. The check also skips self-referencing initializers, structured bindings that call `get()` and pointer reads from fields or bindings.

To shorten the lifetime of a class object, the check requires [pure value aggregates](../initialization/aobus-modernize-use-std-to-array.md#pure-value-aggregates). Nested classes can qualify if every member ultimately holds an arithmetic or enumeration value. For a structured binding of a built-in array, class elements must have no nested class members.

## Options

| Option | Type | Default |
| --- | --- | --- |
| `MaxDeclarationLength` | Unsigned integer | `60` |
| `RaiiTypes` | Name list | `''` |
| `RaiiSuffixes` | Suffix list | `''` |

`MaxDeclarationLength` is the inclusive limit in source bytes, excluding indentation and the trailing semicolon. Zero disables suggestions to move declarations. An empty or invalid unsigned integer produces a configuration warning and falls back to `60`.

`RaiiTypes` adds exact, fully qualified class or class template names without template arguments. A leading `::` is optional. `RaiiSuffixes` adds literal endings of qualified names. Both lists are case-sensitive and semicolon-separated. Entries are trimmed, empty entries are ignored and patterns are not interpreted. Each setting replaces its own list. Empty lists leave only the built-in names: `std::unique_ptr`, `std::shared_ptr`, `std::future`, `std::jthread`, `std::lock_guard`, `std::unique_lock`, `std::shared_lock` and `std::scoped_lock`.

```yaml
Checks: '-*,aobus-readability-use-if-init-statement'
CheckOptions:
  aobus-readability-use-if-init-statement.MaxDeclarationLength: 38
  aobus-readability-use-if-init-statement.RaiiTypes: 'pool::Slot;net::Connection'
  aobus-readability-use-if-init-statement.RaiiSuffixes: 'Lease;Permit'
```

This keeps `pool::Slot` in its original scope even through a type alias, but does not exempt an unrelated global `Slot`. It also keeps `ReadPermit` and `std::optional<ReadPermit>`. The check looks through pointers, arrays and template type arguments. A name match alone is enough to skip a move; it does not prove ownership. The [nodiscard check](../modernize/aobus-modernize-nodiscard-usage.md) assesses ownership separately and has its own settings.

[Check index](../../../../CHECKS.md) · [Explicit comparisons in `if` conditions](aobus-implicit-bool-conversion-in-init.md) · [Test cases](../../../../test/readability/aobus-readability-use-if-init-statement/)
