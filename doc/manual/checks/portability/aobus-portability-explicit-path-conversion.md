# aobus-portability-explicit-path-conversion

In C++17 and later, make the encoding explicit when converting between narrow text and `std::filesystem::path`. A `std::string` alone does not tell the reader whether its bytes represent UTF-8, a native path or text in some other encoding. The check reports the conversion, not a proven encoding error.

## Examples

```cpp
#include <filesystem>
#include <string>

void save(std::string const& bytes, std::filesystem::path const& file) {
  std::filesystem::path input{bytes};          // Warning: what encoding do the bytes use?
  std::filesystem::path log{"messages.log"}; // ASCII literal
  auto text = file.generic_string();           // Warning: narrow output
  auto utf8 = file.generic_u8string();         // UTF-8 with generic separators
  auto native = file.native();                 // Platform-native representation
}
```

Use `u8string()` for UTF-8 with native separators. From C++20, both UTF-8 accessors return `std::u8string`, not `std::string`. For UTF-8 input in C++20, pass `char8_t` text such as `u8"café"`. In C++17 the same literal has `char` elements and can still trigger the check. Don't relabel arbitrary bytes as UTF-8; decode them according to their source.

## When the check stays silent

- It checks construction, including a pair of iterators over `char`, and narrow results of `string()` and `generic_string()`. It does not check assignment or `append` unless they construct a path.
- ASCII literals, constant variables initialized from them, conditionals with two ASCII branches, the standard `s` and `sv` suffixes and single-argument `std::string` or `std::string_view` wrappers can establish ASCII input. A counted string constructor or a user-defined conversion need not preserve the original text.
- Native text from a path, such as `file.native()` or `file.c_str()`, and constructors with an explicit `std::locale` are exempt.
- Unevaluated operands such as `decltype(file.string())` and `requires` expressions do not perform a conversion. If a lambda appears in such an operand, the check skips its capture initializers but still checks its body, which can run when the lambda is called.
- A conversion depending on a template argument is not diagnosed from an instantiation alone.

## Options

| Option | Type | Default |
| --- | --- | --- |
| `SourceRoots` | JSON array encoded as a string | `[]` |
| `ExcludedPathPattern` | LLVM regular expression | `''` |
| `IncludedPathPattern` | LLVM regular expression | `''` |
| `ConstructionAdvice` | String | `make the source encoding explicit` |
| `ConversionAdvice` | String | `use u8string() or generic_u8string() for UTF-8 text, or native() for native paths` |

The paths here identify **source files containing conversions**, not the runtime paths being converted. For a `string()` or `generic_string()` call, the filter uses the file that spells the member name, even when a macro supplies the receiver.

1. Set `SourceRoots` to a JSON array of directory names, enclosed in YAML quotes. Each entry must be absolute after [environment variable expansion](../../configuration.md#share-paths-across-checkouts). The list replaces the default. On POSIX, repeated leading slashes count as one and a backslash in a POSIX path is part of the name.
2. `ExcludedPathPattern` exempts matching root-relative paths, with `/` separators and no leading slash. Use `^` to match from the start. Windows-style roots match case-insensitively and pass lowercase paths to the regular expressions. An empty exclusion, no usable roots or a file outside every root grants **no exemption**.
3. `IncludedPathPattern` restores checking for matching exclusions. An empty value restores none. By itself it does not restrict checking to matching files.

The longest matching root wins. If the path as written matches no root, the check also tries resolved paths through symbolic links.

On POSIX, `/work/link/..` follows the link first, so `..` names the parent of the link's target, which need not be `/work`. On Windows, Win32 normalizes `C:/work/link/..` to `C:/work` before following the link.

Malformed JSON, a non-array value, invalid entries or invalid regular expressions produce configuration diagnostics. Valid roots in a mixed array still apply. An empty string is not valid JSON; use `'[]'` to clear the roots.

`ConstructionAdvice` and `ConversionAdvice` replace the text after the semicolon in their respective warnings. These are literal strings, not format strings. An empty string removes the advice, not the diagnostic.

```yaml
Checks: '-*,aobus-portability-explicit-path-conversion'
CheckOptions:
  aobus-portability-explicit-path-conversion.SourceRoots: '["/work/app"]'
  aobus-portability-explicit-path-conversion.ExcludedPathPattern: '^vendor/'
  aobus-portability-explicit-path-conversion.IncludedPathPattern: '^vendor/adapters/'
  aobus-portability-explicit-path-conversion.ConstructionAdvice: 'use decodeFilename()'
  aobus-portability-explicit-path-conversion.ConversionAdvice: 'use encodeFilename()'
```

With this configuration, `/work/app/vendor/io.cpp` is exempt. `/work/app/vendor/adapters/io.cpp` and `/work/tools/io.cpp` still receive the custom messages.

[Check index](../../../../CHECKS.md) · [Configuration](../../configuration.md) · [Tests](../../../../test/portability/aobus-portability-explicit-path-conversion/)
