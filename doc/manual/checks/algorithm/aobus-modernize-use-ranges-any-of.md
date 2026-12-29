# aobus-modernize-use-ranges-any-of

In C++20 and later, use `std::ranges::any_of`, `none_of` or `all_of` when a predicate search only tests whether a match exists. The result is already a boolean, so there is no iterator to compare with the end of the range.

## Examples

For a named range `r` and predicate `p`, either order of the comparison works:

| Comparison | Recommendation |
| --- | --- |
| `std::ranges::find_if(r, p) != r.end()` | `std::ranges::any_of(r, p)` |
| `std::ranges::find_if(r, p) == r.end()` | `std::ranges::none_of(r, p)` |
| `std::ranges::find_if_not(r, p) == r.end()` | `std::ranges::all_of(r, p)` |
| `std::ranges::find_if_not(r, p) != r.end()` | `!std::ranges::all_of(r, p)` |

Keep any projection argument. For example, a search for a failing score can test the score without changing the predicate:

```cpp
#include <algorithm>
#include <vector>

struct Result { int score; };
constexpr auto passes = [](int score) { return score >= 60; };

bool allPassed(std::vector<Result> const& results) {
  return std::ranges::find_if_not(results, passes, &Result::score) == results.end();
}

bool allPassedDirect(std::vector<Result> const& results) {
  return std::ranges::all_of(results, passes, &Result::score);
}

auto firstFailure(std::vector<Result> const& results) {
  // Keep the search when the caller needs the iterator.
  return std::ranges::find_if_not(results, passes, &Result::score);
}
```

## When the check stays silent

The check requires the range overload, not an iterator pair. Both sides must name the same stable, non-volatile range: a variable, structured binding or field path such as `store.items`. `other.items.end()` is not the end of `store.items`, even though both paths use the same field declaration. Repeated calls such as `next()` and overloaded `operator->` do not qualify.

The comparison must return `bool` by value. A custom sentinel can return a reference or an object convertible to `bool`, which `any_of`, `none_of` and `all_of` would not preserve. The algorithm compares named iterators and sentinels. The check skips comparisons that select a different overload or template specialization for those lvalues, or that depend on a custom conversion such as a sentinel's conversion to a pointer. It also skips an `end()` that returns a polymorphic sentinel by reference: `std::ranges::end` returns a value, so copying the base object can change the comparison.

The end can come from `r.end()`, `std::end(r)` or `std::ranges::end(r)`, including corresponding `cend` forms for standard containers. If the end expression selects a different iterator type, including through `cend()` or `std::end<const V>(v)`, the mixed-iterator comparison must use the library's operator, not a user-defined overload. An unrelated free `end` function does not qualify. For a custom range, the comparison must use the same end function as the search. If the search calls `r.end()`, the check does not assume the range's own `r.cend()` returns the same position. It also skips a different overload such as `r.end<1>()` or a call such as `r.Base::end()` that bypasses virtual dispatch.

Review observable side effects in a custom `end()` or comparison before changing the code: the replacement can evaluate them fewer times or use a different comparison operator.

A comparison inside a `requires` expression can test whether `r.end()` exists, which `any_of` need not require. The check skips these comparisons and those completed by a macro body, but examines a whole comparison passed as one macro argument.

Every instantiation in the translation unit, including each element of a pack expansion, must support the same recommendation. For example, a pack containing both `find_if` and `find_if_not` needs two different replacements. Check other supported types before editing generic code. To retain a particular comparison, put `// NOLINTNEXTLINE(aobus-modernize-use-ranges-any-of)` on the preceding line.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Search for a value](aobus-modernize-use-ranges-contains.md) · [Test fixture](../../../../test/algorithm/aobus-modernize-use-ranges-any-of/default.cpp)
