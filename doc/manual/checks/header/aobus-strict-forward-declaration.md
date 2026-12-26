# aobus-strict-forward-declaration

Replace a direct include with a forward declaration when a header needs only the class name. This keeps users of the header from depending on the full definition. The check runs in any C++ mode, not in C.

Analyze the header **as the main file**, using the project's compile flags and include paths. Specify `-x c++-header` if the compiler would otherwise select C. Checking a `.cpp` file with a header filter is not enough.

By default, the check recognizes `.h`, `.hh`, `.hpp` and `.hxx`, but not `.inc`, `.inl`, `.ipp` or `.tpp`. It matches the main file's extension against clang-tidy's global [`HeaderFileExtensions`](../../integration.md#headers) list, ignoring case even for custom extensions. The file that defines the class need not have a matching extension.

## Examples

Suppose `item.h` defines `struct Item { int id; };`. In `catalog.h`, neither the field nor the parameter needs the definition:

```cpp
#include "item.h"

struct Catalog {
  Item* current;
  void select(Item const& item);
};
```

Replace the include in `catalog.h` and include `item.h` in the source file that uses the members of `Item`:

```cpp
struct Item;

struct Catalog {
  Item* current;
  void select(Item const& item);
};
```

If `catalog.h` also defines `inline int id(Item const& item) { return item.id; }`, keep the include. The parameter is still a reference, but accessing `id` needs the complete type. For a class in a namespace, put the forward declaration in that same namespace, including any inline namespaces.

The check looks at non-static fields and pointer or reference parameters. It recognizes raw pointers, references, `std::unique_ptr` and `std::shared_ptr`, including nested uses such as a `std::vector<std::unique_ptr<Item>>` field. A `std::shared_ptr<Item> const&` parameter qualifies, but a smart pointer passed by value does not. A `std::weak_ptr<Item>` field alone does not trigger the check by default.

### Before removing an include

For `std::unique_ptr<Item>` with the default deleter, destruction, move assignment and `reset` need the definition of `Item`. An implicit destructor may not be used until another file creates an object. You may need to declare the owning class's destructor in the header and define it in a source file after including `item.h`. Check inline constructors and other operations that can destroy the pointee too.

Each warning points to **one include** and lists all the declarations to put in its place. For example, if `item.h` defines both `Item` and `Tag` and the header uses pointers to both, the replacement is `struct Item; struct Tag;`, not either declaration alone. The check tries that edit in memory with the other direct includes untouched. If two different includes get warnings, apply one change and rerun the check before accepting the other.

The check compares the main header, other included project code and relevant standard library template instantiations. If a transitive include still supplies the definition after the edit, a second trial withholds the definition to check that the code does not need it. There are at most four extra compilations **in total** per main header. A failed trial also uses the budget, so later candidates can go unreported.

A warning means the comparison found no difference with the current flags and standard library. It does **not** cover files that include this header, their template arguments or other build configurations. Check for callers relying on transitive includes and rebuild affected targets before accepting the change.

## When the check stays silent

- The check needs a single active, directly written `#include` of the defining file in the main header. It skips repeated directives for that file, macro-expanded header names and directives it cannot replace on one physical line. An indirect or forced include alone does not qualify. Return types and local variables alone do not prompt a suggestion.
- The check skips system definitions, class templates and their specializations, nested classes, classes in anonymous namespaces and classes already declared in the main file. Naming the class only through a type alias does not qualify.
- An include stays if the replacement fails to compile, loses a needed declaration or macro, or changes what the comparison sees. For example, another header may select a different overload or built-in operator, a constant or string literal may change, or packing may move a field without changing the class's size or alignment.
- Definitions with startup or cleanup effects can disappear or change order even when nothing refers to them. The check compares their order across the main header and included files. It also checks explicit `[[gnu::init_priority]]` on objects with such effects and the priorities of functions marked `[[gnu::constructor]]` or `[[gnu::destructor]]`.
- Even if the code compiles, the check is conservative about classes used as elements of standard containers, pointers to members whose size can depend on the class in the Microsoft ABI, and operands passed to code that depends on template parameters. It also withholds advice when a concept, trait or unevaluated operand can depend on completeness in a way the comparison cannot establish, or when nested type names are too long to compare.

## Options

Set `HeaderFileExtensions` at the top level of `.clang-tidy`, not under `CheckOptions`, to replace the defaults. An empty list (`[]`) selects nothing. An empty entry (`''`) matches a trailing dot, not a filename without a dot.

| Option | Type | Default |
| --- | --- | --- |
| `CustomSmartPointerNames` | Name list | `''` |

Add class templates that behave like `std::unique_ptr` and take the pointee as their first template argument. Supply declaration names without template arguments, separated by semicolons. The list replaces any previous custom list, not the built-ins. Whitespace around entries and empty entries are ignored. An empty list adds nothing.

```yaml
Checks: '-*,aobus-strict-forward-declaration'
CheckOptions:
  aobus-strict-forward-declaration.CustomSmartPointerNames: 'library::Handle;Owner'
```

This considers a `library::Handle<Item>` field but not `other::Handle<Item>`. A bare `Owner` matches that name in any namespace. Prefer a qualified name, with or without a leading `::`; inline namespaces may be omitted. Matching is case-sensitive. Name the underlying class template, not an alias or a specialization such as `library::Handle<Item>`; unrecognized names have no effect.

[Check index](../../../../CHECKS.md) · [Default fixture](../../../../test/header/aobus-strict-forward-declaration/default.h) · [Custom pointers](../../../../test/header/aobus-strict-forward-declaration/custom.h) · [Compilation cases](../../../../test/header/aobus-strict-forward-declaration/scenario.txt) · [Header definitions](../header/aobus-readability-header-function-definition.md)
