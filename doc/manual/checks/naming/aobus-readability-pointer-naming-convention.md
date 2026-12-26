# aobus-readability-pointer-naming-convention

Reserve `Ptr` for managed pointers and avoid Hungarian prefixes such as `p` in `pItem`. The name then distinguishes a managed handle from a raw pointer without implying that every handle owns its target. The raw pointer rules apply in C and C++. The default smart pointers require C++11, and structured bindings require C++17.

## Examples

```cpp
#include <memory>

void before(std::shared_ptr<int> item);   // Warning: missing Ptr.
void after(std::shared_ptr<int> itemPtr); // Preferred.

struct Row {
  int* dataPtr;   // Warning: reserved suffix.
  int* data;      // Preferred.
  int* pCount;    // Warning: Hungarian prefix.
  int* count;     // Preferred.
  int* ptr;       // The lowercase name ptr works for either kind.
  std::weak_ptr<int> ownerPtr_;
};
```

The rule covers variables, parameters, fields and individual structured bindings. It follows type aliases and includes references to pointers. Function pointers are raw pointers; pointers to members are not. A name can trigger both a prefix and a suffix warning.

## When the check stays silent

A generic `T` does not establish a pointer type just because a caller supplies one. A declared `std::unique_ptr<T>` does. For a dependent `auto` initializer the check can also recognize a managed pointer construction or a named factory if lookup is closed and all candidates accepting the argument count return managed pointers. This includes `std::make_unique`, `std::make_shared`, `std::allocate_shared` and their `_for_overwrite` variants when their corresponding types are configured. A call that still permits argument-dependent lookup does not establish this factory rule.

The check skips implicit declarations, placeholder names and names supplied by a macro body. A name written as a macro argument can still be checked. It does not classify a function by its return type.

## Options

| Option | Type | Default |
| --- | --- | --- |
| `ManagedPointerTypes` | Name list | `::std::shared_ptr;::std::unique_ptr;::std::weak_ptr` |
| `ManagedPointerSuffix` | String | `Ptr` |
| `HungarianPrefixes` | Name list | `p;_p` |

Lists replace their defaults. Separate literal entries with semicolons; surrounding whitespace and empty entries are ignored.

- `ManagedPointerTypes` names classes or class templates, not aliases or template argument lists. Names are case-sensitive and start at global scope, with or without a leading `::`. `Owner` matches `::Owner`, not `lib::Owner`; to check the latter, list `lib::Owner`. Inline namespaces may be omitted. The same matching rules apply to declared types and dependent initializers. Clearing the list stops checking managed types; it does **not** release the reserved suffix for raw pointers.
- `ManagedPointerSuffix` is a literal, case-sensitive ending. The check tests both the written name and the name without trailing underscores, so `Ptr_` can itself be a configured suffix. A managed pointer's entire name, apart from outer underscores, can also equal the suffix ignoring case: `ptr`, `_ptr` and `PTR` pass. For raw pointers only the exact ending is forbidden: `ptr` passes but `Ptr` does not. Clearing the suffix disables the distinction, not the prefix rule.
- `HungarianPrefixes` forbids each exact prefix immediately before an uppercase letter on either kind of pointer. `pItem` and `_pItem` fail by default, but `p` and `preset` pass. An empty list disables this rule.

```yaml
Checks: '-*,aobus-readability-pointer-naming-convention'
CheckOptions:
  aobus-readability-pointer-naming-convention.ManagedPointerTypes: '::std::unique_ptr;::library::Handle'
  aobus-readability-pointer-naming-convention.ManagedPointerSuffix: 'Ref'
  aobus-readability-pointer-naming-convention.HungarianPrefixes: 'lp;hp'
```

This accepts `library::Handle<int> fileRef` but reports `int* countRef` and `int* lpCount`. `std::shared_ptr` is no longer on the list.

[Check index](../../../../CHECKS.md) · [Default examples](../../../../test/naming/aobus-readability-pointer-naming-convention/default.cpp) · [Custom handles](../../../../test/naming/aobus-readability-pointer-naming-convention/custom.cpp) · [Class and struct field prefixes](aobus-readability-identifier-naming-extensions.md)
