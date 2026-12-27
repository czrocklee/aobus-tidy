# aobus-readability-identifier-naming-extensions

Use a `struct` for public data and a `class` for encapsulated state. In all C++ modes, the check applies these rules to named non-static fields:

| Record | Field access | Spelling |
| --- | --- | --- |
| `struct` | Public | No `_` prefix, as in `readCount` |
| `class` | Private or protected | `_camelCase`, as in `_readCount` |

Methods can have any access in either kind of record.

## Choosing the interface

Decide whether callers should access the data directly before renaming fields. Changing `struct` to `class` or vice versa changes the default access for both members and base classes. Review access labels and inheritance to preserve the intended interface.

```cpp
struct Totals {
  int readCount;   // Public data.
private:
  void reset();    // A private method is fine.
  int _limit;      // Warning: consider a class for encapsulated state.
};

class Counter {
public:
  int count() const { return _readCount; }
  int limit;       // Warning: consider a struct if this is public data.
private:
  int _readCount;  // Private state.
};
```

The check reports an access conflict once per record, at the first conflicting field. It skips spelling advice for all fields with conflicting access but still checks the others. For example, naming `Totals::readCount` `_readCount` would trigger a prefix warning even though `Totals` also has a private field.

After the prefix, a class field must start with a lowercase letter and contain no underscores. For example, `_readCount` passes but `_read_count` does not. For public struct fields this check only rejects the prefix; it does not enforce camel case on `read_count`.

## When the check stays silent

The check skips unions and anonymous structs whose fields become members of the enclosing record. An unnamed struct with a named object, such as `struct { int _width; } _size;` inside a class, is different: `_width` is checked as a struct field and `_size` as a class field.

The check skips static members, unnamed fields, fields in system headers and names expanded from macros. A field named `_` is exempt from spelling checks. The check examines template definitions and explicit specializations, not each instantiation.

## Options

This check has no options. Remove the former `ClassMemberPrefix` key from existing configurations.

To require `m_readCount` instead of `_readCount`, disable this check and use LLVM's `readability-identifier-naming`. LLVM does not enforce the class and struct access policy above.

With [Bazel](../../integration.md#bazel-plugin), remove the inherited ignore patterns with `None` and set both case and prefix. The [optional](aobus-readability-optional-naming-and-usage.md) and [result](aobus-readability-result-naming-convention.md) checks also need to recognize `m_` to accept fields such as `m_optLimit` and `m_res`:

```starlark
load("@aobus_tidy//:options.bzl", "aobus_options")

aobus_options(
    name = "project_options",
    checks = ["-aobus-readability-identifier-naming-extensions"],
    check_options = {
        "readability-identifier-naming.MemberIgnoredRegexp": None,
        "readability-identifier-naming.PrivateMemberIgnoredRegexp": None,
        "readability-identifier-naming.ProtectedMemberIgnoredRegexp": None,
        "readability-identifier-naming.PrivateMemberCase": "camelBack",
        "readability-identifier-naming.ProtectedMemberCase": "camelBack",
        "readability-identifier-naming.PrivateMemberPrefix": "m_",
        "readability-identifier-naming.ProtectedMemberPrefix": "m_",
        "aobus-readability-optional-naming-and-usage.IgnoredPrefix": "m_",
        "aobus-readability-result-naming-convention.MemberPrefix": "m_",
    },
)
```

Pass `options = ":project_options"` to `clang_tidy`. For [`.clang-tidy`](../../../../.clang-tidy), append the same negative glob to `Checks`. Under `CheckOptions`, delete the three entries marked `None` and set the remaining values as shown, including `IgnoredPrefix` and `MemberPrefix`.

[Check index](../../../../CHECKS.md) · [Default examples](../../../../test/naming/aobus-readability-identifier-naming-extensions/default.cpp) · [Result names](aobus-readability-result-naming-convention.md) · [Optional names](aobus-readability-optional-naming-and-usage.md)
