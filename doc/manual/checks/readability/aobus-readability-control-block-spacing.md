# aobus-readability-control-block-spacing

Separate control flow from surrounding code with blank lines, but keep blank lines out of the start and end of a block. The check applies in C and C++ with no minimum standard version. It covers `if`, `switch`, loops (including range-based `for`) and C++ `try`/`catch`.

## Examples

```cpp
int before(int n) {

  int result = n;
  if (n < 0) {
    result = 0;
  }
  return result;
}

int after(int n) {
  int result = n;

  if (n < 0) {
    result = 0;
  }

  return result;
}

int clamp(int n) {
  int result = n;
  // Negative readings mean the sensor is offline.
  if (n < 0) {
    result = 0;
  }

  return result;
}
```

A leading comment on its own line provides separation. Put it directly above the statement, without a blank line between them. A comment at the end of a line belongs to the code on that line and does not replace the blank line below it.

## Where to put the blank line

- Leave a blank line before a control statement, even if its body has no braces. After a braced control body, leave a blank line before the next statement. Do not separate `else` or `catch` from its chain. For `do`/`while`, put the blank line after the final semicolon, even if the diagnostic points at `}`.
- Keep an attached `#pragma` with the statement below it. Put the blank line **above** the pragma. Comments can intervene, but a blank line breaks the attachment. A pragma containing `pop`, `pop_macro`, `end` or `endregion`, such as `#pragma pack(pop)`, belongs to the code above instead.
- Remove blank lines immediately inside `{` and `}` of statement blocks, including function bodies. This rule is not limited to control statements.

## When the check stays silent

No separator is needed just after an opening brace or label, just before a closing brace, or across a conditional directive such as `#if`, `#else` or `#endif`. Other directives, such as `#define`, do not provide that separation.

A control statement used directly as the unbraced body of another needs no separate leading gap. Function-try-blocks need no surrounding blank lines, but control statements inside them still count. The check also skips surrounding gaps for control statements inside a block written entirely on one line. A one-line `if` inside a **multiline** function can still need separation.

The ordinary spacing rules inspect control statements and braces written in user code, not those supplied by macro expansions. The optional name check below examines the source text instead.

## Options

| Option | Type | Default |
| --- | --- | --- |
| `TestBlockMacros` | Name list | `''` |

`TestBlockMacros` adds the **before** rule for test blocks. Supply a semicolon-separated list of exact, case-sensitive identifiers. Whitespace around entries and empty entries are ignored. The setting replaces the list; an empty list disables this extra rule. Patterns and qualified names do not match individual identifiers.

```yaml
Checks: '-*,aobus-readability-control-block-spacing'
CheckOptions:
  aobus-readability-control-block-spacing.TestBlockMacros: 'CASE;SCENARIO'
```

With this configuration, consecutive lines `SCENARIO(first) {}` and `SCENARIO(second) {}` need separation before the second `SCENARIO`. The name must appear where a statement can start and be followed by `(` or `{`, ignoring comments. Names in directives do not count. No macro expansion is required, so an ordinary call with the same spelling can also match.

[Check index](../../../../CHECKS.md) · [Test cases](../../../../test/readability/aobus-readability-control-block-spacing/)
