# aobus-license-header

Put an SPDX license identifier on the first line so readers and tools can find the license in a predictable place. The check runs in C and C++ and inspects only the main file. To check a header, pass it directly to clang-tidy.

## Examples

A copyright notice before the identifier triggers a warning, even when the identifier is on the next line:

```cpp
// Copyright (c) 2026 Example Contributors
// SPDX-License-Identifier: MIT
int version();
```

Put the identifier first:

```cpp
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Example Contributors
int version();
```

The line must start with `// SPDX-License-Identifier: `, including the space after the colon. Leading indentation, a blank first line and a block comment such as `/* SPDX-License-Identifier: MIT */` do not qualify. The check trims whitespace around the rest of the line and requires some text to remain.

## When the check stays silent

The check skips a leading UTF-8 byte order mark and ignores a file that is empty after that. A file containing only whitespace is **not** empty.

By default, `// SPDX-License-Identifier: MIT-0` also passes. The check does not parse SPDX expressions, validate identifiers against a registry or check the copyright notice.

## Options

| Option | Type | Default |
| --- | --- | --- |
| `RequiredLicense` | String | `''` |

Set `RequiredLicense` to the exact text required after the prefix, without the prefix itself. The check trims both the option and the identifier, then compares them case-sensitively. An empty or whitespace-only setting accepts any nonempty text. An expression is treated as literal text, not a list of alternatives.

```yaml
Checks: '-*,aobus-license-header'
CheckOptions:
  aobus-license-header.RequiredLicense: MIT
```

This accepts `MIT` but rejects `MIT-0`, `MIT OR Apache-2.0` and `MIT` followed by a comment on the same line.

[Check index](../../../../CHECKS.md) · [License fixtures](../../../../test/header/aobus-license-header/) · [First-line cases](../../../../test/header/aobus-license-header/scenario.txt)
