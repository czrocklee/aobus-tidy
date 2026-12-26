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

For a different prefix such as `m_`, disable this check and configure LLVM's `readability-identifier-naming.PrivateMemberPrefix` and `ProtectedMemberPrefix` instead. If you started from [STRICT](../../../../.clang-tidy), also remove its private and protected member ignore patterns. The LLVM naming check does not enforce the class and struct access policy above.

[Check index](../../../../CHECKS.md) · [Default examples](../../../../test/naming/aobus-readability-identifier-naming-extensions/default.cpp) · [Result names](aobus-readability-result-naming-convention.md) · [Optional names](aobus-readability-optional-naming-and-usage.md)
