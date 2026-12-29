# aobus-modernize-use-ranges-contains

In C++23 and later, prefer `std::ranges::contains` when a search or count only tests membership. It returns a boolean and, unlike `std::ranges::count`, can stop at the first match.

## Examples

```cpp
#include <algorithm>
#include <istream>
#include <ranges>
#include <vector>

bool hasZero(std::vector<int> const& v) {
  return std::ranges::find(v, 0) != v.end();  // Before
}

bool hasZeroDirect(std::vector<int> const& v) {
  return std::ranges::contains(v, 0);         // After
}

bool readThroughEnd(std::istream& input) {
  auto numbers = std::views::istream<int>(input);
  return std::ranges::count(numbers, 0) > 0;  // Keep reading after a match.
}
```

Use `std::ranges::contains(v, x)` for `std::ranges::count(v, x) != 0` or `std::ranges::count(v, x) > 0` as well. Use `!std::ranges::contains(v, x)` for `find` equal to the end or `count` equal to zero. The check accepts either operand order for `==` and `!=`, but not `0 < std::ranges::count(v, x)`.

Keep the search projection unless it is an empty `std::identity{}`, which is already the default. For example, to look for an integer ID in a `std::vector<Row>`:

```cpp
std::ranges::find(rows, id, &Row::id) != rows.end();  // Search for the first match.
std::ranges::count(rows, id, &Row::id) > 0;           // Count all matches.
std::ranges::contains(rows, id, &Row::id);            // Ask whether any row has this ID.
```

With `find`, the projection can also be a function or lambda: pass it to `contains` unchanged. With `count`, even the equality test matters. Suppose the first key matches, but comparing a later key throws. `count(keys, key) > 0` throws; `contains(keys, key)` can return `true`. The check therefore skips user-defined equality and conversions even without a projection or with `std::identity{}`. It also skips a projection such as `checkedId` that might throw on a later row.

## When the check stays silent

The comparison must return `bool` by value. A custom sentinel can return a reference or an object convertible to `bool`; `contains` would lose that result. As with [predicate searches](aobus-modernize-use-ranges-any-of.md#when-the-check-stays-silent), naming the iterator and sentinel must not change the comparison. For both `find` and `count`, the final `!=` inside `contains` must also return `bool` by value, even if the original expression uses `==`. A search loop can use an explicit conversion to `bool` that a return statement cannot.

Standard libraries differ in how they compare the result of `find` with the sentinel. The check skips the rewrite if naming the sentinel or storing the iterator in a `const` local before comparing it with `end()` would select a different overload.

Review observable side effects in a custom `end()` or comparison before changing the code: `contains` can evaluate them fewer times or use a different comparison operator.

Both algorithms must use the range overload. The range must be a non-volatile variable, structured binding or stable field path such as `store.items`, not a call or a path through overloaded `operator->`.

- **Search:** The comparison must use the same range's end, via a member, `std::end` or `std::ranges::end`. For standard containers, an end expression selecting a different iterator type, including `cend` or `std::end<const V>(v)`, must not select a user-defined mixed-iterator comparison. For a custom range, the comparison must use the same end function as the search. If `find` calls `r.end()`, the check does not assume the range's own `r.cend()` returns the same position. A different `end` overload or a qualified call that bypasses virtual dispatch can also change the result.
- **Count:** The check looks for a direct comparison with an integer literal zero, not a saved count. The search value and the element being compared must both be non-volatile, non-enum scalars; they need not have the same type. With a data-member projection such as `&Row::id`, this test applies to the field, which must be read directly from the element, not through a pointer or proxy. Class and enum comparisons are skipped even when a particular `operator==` has no side effects.

For `count`, the supported ranges are built-in arrays, `std::array`, `span`, `initializer_list`, standard strings and string views, vectors, deques, lists, forward lists, and ordered and unordered sets and maps including their `multi` variants. A supported container name alone is not enough: the check examines what its iterator yields. For example, it skips a mutable `std::vector<bool>` because dereferencing its iterator returns a proxy, not a `bool`. It also withholds advice for class-type container pointer aliases or user-defined iterator operations: visiting fewer elements can skip calls to those operators.

The check skips comparisons inside `requires` expressions, where replacing a test for `v.end()` could change the requirement. It examines a comparison passed as one macro argument, not one completed by the macro body. The same recommendation must apply to every instantiation in the translation unit, including each element of a pack expansion. Check other supported types before changing generic code.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Predicate searches and end matching](aobus-modernize-use-ranges-any-of.md) · [Test fixture](../../../../test/algorithm/aobus-modernize-use-ranges-contains.cpp)
