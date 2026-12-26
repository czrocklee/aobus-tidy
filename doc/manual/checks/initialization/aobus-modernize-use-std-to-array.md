# aobus-modernize-use-std-to-array

In C++20 and later, prefer `std::to_array<T>({...})` when the initializer lists every element of a `std::array`. The list determines the size, so adding an element doesn't require updating a separate count. Keep `T` explicit: the literals alone may suggest the wrong element type.

## Examples

```cpp
#include <array>

constexpr auto oldRatios = std::array<double, 2>{1, 2}; // Warns.
constexpr auto ratios = std::to_array<double>({1, 2});

struct Point { int x, y; };
std::array oldPath{Point{1, 2}, Point{3, 4}}; // Warns.
auto path = std::to_array<Point>({{1, 2}, {3, 4}});

std::array<int, 3> partial{1, 2}; // Keep the third, zero-initialized element.
```

`std::to_array({1, 2})` would give `std::array<int, 2>`, not `std::array<double, 2>`. The check also reports a declaration such as `std::array<int, 2> values{1, 2}`. With deduction, it looks for an element type written in the list, as in `oldPath`. The separate [CTAD check](aobus-modernize-use-ctad.md) covers `std::array values{1, 2}`.

## When the check stays silent

- The array is empty, has an implicit tail, copies another array or has a template-dependent extent. A matching count in one instantiation isn't enough.
- Braces around aggregate elements are missing. For example, `std::array<Point, 2> flat{1, 2, 3, 4}` lists fields, not two `Point` initializers.
- The initializer refers to the array itself, even in `decltype`. The check follows direct references and constant pointers such as `constexpr auto p = &values;` to an earlier declaration of the array. A later element can read `(*p)[0]`, but `std::to_array` would evaluate that read before constructing `values`. Reading another array is fine.
- The declared type uses the variable's own unqualified name. Moving that type after `=` could make the name refer to the variable instead.
- The element type is an array or has top-level `const` or `volatile`. `std::to_array` strips those qualifiers. A pointer to `int const` is fine; a `const` pointer is not.
- A class element fails the rule below or lacks a simple move constructor. The check doesn't recommend introducing a user-defined move.

## Pure value aggregates

`Point` above is a **pure value aggregate**, and so is `struct Rect { Point first, last; };`. Every class in the chain must be a complete, trivial aggregate with no bases. Each non-static data member must be an arithmetic value, an enumeration value or another pure value aggregate. A `volatile` qualification, union, array, pointer or reference at any level rules it out. There are no exceptions for library types such as `std::pair<int, int>` or `std::string_view`.

`std::to_array` constructs the result's elements from a temporary array. Even if the move is trivial, a member's constructor could have saved an address into that temporary. The [if-init check](../readability/aobus-readability-use-if-init-statement.md) uses the same rule when moving a declaration into an `if` or `switch` would shorten the object's lifetime.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Test cases](../../../../test/initialization/aobus-modernize-use-std-to-array.cpp)
