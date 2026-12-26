# aobus-readability-redundant-using-directive

Remove `using namespace` directives that name the current namespace or, inside a function, an enclosing namespace. Unqualified lookup usually finds those names without the directive. This check applies in all C++ language modes.

## Examples

```cpp
namespace lib {
struct Item {};
using namespace lib; // Reported: remove this line.

namespace detail {
Item before() {
  using namespace lib; // Reported: the block already sees lib::Item.
  return Item();
}

Item after() {
  return Item();
}
}

namespace exports {
using namespace lib; // Keep: enables qualified lookup through exports.
}
}

lib::exports::Item item;
```

Moving the directive from a function body to a named nested namespace can change its effect. Without the directive in `exports`, `Item` would still be visible **inside** `exports`, but `lib::exports::Item` would no longer work.

The check follows namespace aliases. With `namespace api = lib;`, writing `using namespace api;` in `before` gives the same warning. Inside an unnamed namespace directly within `lib`, the check also treats `using namespace lib;` as naming the current namespace.

## When the check stays silent

- A directive at namespace scope names an enclosing namespace from a named nested namespace, including an inline namespace. Qualified lookup can follow the directive even if the file never uses that spelling.
- Following other directives in the nominated namespace could make names visible in a nearer scope. For example, suppose `lib` contains `using namespace detail::exact;`. Inside a function in `lib::detail`, `using namespace lib;` can add `exact::pick(int)` to the overloads found alongside `detail::pick(long)`. Removing it could change what `pick(0)` calls.
- The directive names an unrelated namespace or starts in a macro expansion or system header. The check does not search for unused imports or duplicate directives in general.

A declaration such as `using std::abs;` imports one name, not a namespace. This check leaves it alone, and the [standard C library check](aobus-readability-std-c-library-qualification.md) accepts a call that finds `abs` through that declaration. The [redundant namespace check](aobus-readability-redundant-namespace-qualification.md) examines prefixes on uses of names, not whether to remove a directive.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Test cases](../../../../test/readability/aobus-readability-redundant-using-directive.cpp)
