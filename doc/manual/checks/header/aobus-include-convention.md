# aobus-include-convention

Keep includes before declarations and use consistent header names and delimiters so readers can see a file's dependencies and where the compiler looks for them. The check runs in both C and C++.

## Examples

Suppose `colors.inc` contains the enumerators `red, green, blue` and both forms of `cstddef` find the same system header. The following file has two problems: the system include comes after `Point` and uses quotes.

```cpp
struct Point { int x, y; };
#include "cstddef"

std::size_t countPoints();
```

Move the include to the top and use angle brackets. An include that supplies part of a declaration belongs inside it:

```cpp
#include <cstddef>

struct Point { int x, y; };
std::size_t countPoints();

enum class Color {
#include "colors.inc"
};
```

Use angle brackets for system headers and for names matching `ProjectIncludePrefixes`. The check asks for quotes only when the header has a spelling map entry and falls into neither category.

## When the check stays silent

**Order** is checked only in the main file. To check the order in a header, analyze that header directly. Includes within a declaration, such as a namespace, class, enumeration or array initializer, are exempt from ordering. This includes a fragment supplying the type between `constexpr` and a variable name. If a fragment supplies the end of an initializer, the next include after the declaration is still checked. An empty declaration or the opening of an `extern "C"` block does not by itself start the declarations. An earlier declaration outside that block can still make an include inside it late.

**Names and delimiters** are checked for resolved includes written directly in user files, including headers subject to clang-tidy's header filter. The check skips macro-generated header names for spelling and delimiters, but still checks order. It ignores command-line includes and checks `#include_next` only for order.

For a delimiter change, the name must fit between the new delimiters and the other lookup must find the same file in the same directory. For example, `"net/a>b.h"` cannot use angle brackets because the first `>` would end the name. A quoted name might instead find a neighboring file, or a symlink might give the header different neighbors. Even the same wrapper can use `#include_next` or `__has_include_next` to continue searching. If changing delimiters would change the search position, the check withholds the suggestion when it sees the wrapper continue or probe the search. Review wrappers under other build configurations too.

## Options

| Option | Type | Default |
| --- | --- | --- |
| `ProjectIncludePrefixes` | String list | `''` |
| `IgnoredIncludes` | String list | `''` |
| `IgnoredIncludeSuffixes` | String list | `''` |
| `SpellingMap` | File path | `''` |

Each list replaces its previous value. Separate entries with semicolons. Surrounding whitespace and empty entries are ignored. Matching is literal and case-sensitive, not a glob or regular expression. Empty lists match nothing.

- `ProjectIncludePrefixes` matches the start of the include name without delimiters. Use `foo/` for a directory: `foo` also matches `foobar/x.h`.
- `IgnoredIncludes` matches the entire include name without delimiters.
- `IgnoredIncludeSuffixes` matches the end of the resolved file path, not necessarily the name in the directive. Both ignore lists exempt **only ordering**.
- `SpellingMap` names a JSON file, not inline JSON. An empty string disables mapping. The filename can contain [environment variables](../../configuration.md#share-paths-across-checkouts) but not a NUL character. If the expanded path is relative, clang-tidy resolves it from the working directory of the compile command, not the configuration file. With standalone `--` flags, this is normally the directory where you launched clang-tidy.

```yaml
Checks: '-*,aobus-include-convention'
CheckOptions:
  aobus-include-convention.ProjectIncludePrefixes: 'public/;input/project/'
  aobus-include-convention.IgnoredIncludes: 'generated.h;input/block.h'
  aobus-include-convention.IgnoredIncludeSuffixes: '.inc'
  aobus-include-convention.SpellingMap: 'test/input/include-map.json'
```

### Spelling map format

Run the [custom fixture](../../../../test/header/aobus-include-convention/custom.cpp) from the repository root with `-Itest -isystem test/input/system`. These flags tell Clang where to find headers. The [spelling map](../../../../test/input/include-map.json) tells Aobus which name to recommend for a header Clang has already found. Here the root `.` is the directory containing the map: `test/input/`.

```json
{
  "roots": ["."],
  "paths": {
    "block.h": "input/block.h",
    "entry.h": "api/entry.h",
    "system/mapped.h": "mapped.h"
  }
}
```

Two headers in this map use different delimiters:

- `#include <mapped.h>`: Clang finds `test/input/system/mapped.h` through `-isystem`, so this is a system header even though it has a map entry.
- `#include "input/block.h"`: Clang finds `test/input/block.h` through `-Itest`. It is mapped and matches no project prefix, so the check recommends quotes. It may follow a declaration because it is listed in `IgnoredIncludes`. Like the `.inc` exemption in `IgnoredIncludeSuffixes`, this affects only order.

By contrast, `#include <input/project/item.h>` needs no map entry: its name matches the configured `input/project/` prefix.

For `#include "input/entry.h"`, the map key is `entry.h` and the requested name is `api/entry.h`. A name mismatch takes precedence over a delimiter warning. Unlike a delimiter change, the check does not verify that the requested name resolves to the same file. In this fixture, the search paths do not provide `api/entry.h`: the example demonstrates the diagnostic, not a working replacement.

The JSON fields have these constraints:

- `roots` must be a nonempty array of absolute directory names or `.` for the directory containing the map. Absolute roots for another platform are skipped. If none apply, nothing matches.
- `paths` must be an object. Keys are resolved file paths relative to a root. They must be nonempty after normalization and cannot escape the root. Neither roots nor keys may contain a NUL character. Two keys such as `a.h` and `./a.h` cannot give the same file different spellings. In a host built with `_WIN32`, lookup also normalizes backslashes to `/` and lowercases path keys, so `A.h` and `a.h` cannot have different mappings. The requested spelling retains its case. An empty object maps nothing.
- Values are nonempty include names without surrounding whitespace, control characters, angle brackets, double quotes or backslashes. Use `/` as the separator. An unreadable file, malformed JSON or invalid entry produces a configuration error.

Only the longest matching root is tried, even when its relative path has no entry. If the path as written matches no root, the check retries with symbolic links resolved. A root such as `alias/sub/..` still matches `alias` by name if both designate the same directory. If `sub` links elsewhere and `..` leads to a different directory, the resolved root is used instead.

[Check index](../../../../CHECKS.md) · [Include fixtures](../../../../test/header/aobus-include-convention/) · [Lookup and map cases](../../../../test/header/aobus-include-convention/scenario.txt) · [Forward declarations](../header/aobus-strict-forward-declaration.md)
