# aobus-modernize-use-ranges-min-max

In C++20 and later, prefer `std::ranges::min` or `std::ranges::max` when you need the smallest or largest value, not its position. These algorithms return a copy instead of an iterator. The range must be nonempty, just as it must be to dereference the result of `min_element` or `max_element`.

## Examples

```cpp
#include <algorithm>
#include <array>

using Samples = std::array<int, 4>;

int spread(Samples const& v) {
  int low = *std::min_element(v.begin(), v.end());
  int high = *std::ranges::max_element(v);
  return high - low;
}

int spreadDirect(Samples const& v) {
  int low = std::ranges::min(v);
  int high = std::ranges::max(v);
  return high - low;
}

int& smallest(Samples& v) {
  return *std::ranges::min_element(v);  // The caller can modify the element.
}
```

Keep any comparator and projection. For example, `*std::ranges::min_element(v, {}, project)` becomes `std::ranges::min(v, {}, project)`. The projection chooses how to compare elements, not which value to return.

## When the check stays silent

- The dereference must directly initialize an arithmetic variable or supply an arithmetic return value. The check skips references, saved iterators, writes through the iterator, class-valued results and nested expressions. It does not infer a numeric result from a template instantiation alone.
- The search must cover a whole recognized range: a built-in array, `std::array`, `span`, `initializer_list`, a standard string or string view, a vector, deque, list, forward list or standard associative container. Custom ranges and `volatile` elements are excluded. Copying the extremum can change how often elements are read.
- The `std::ranges` overload can take the range directly, even if it comes from a call. For iterator pairs in either `std` or `std::ranges`, the begin and end accessors must name the same stable range. Member, `std` and `std::ranges` accessors and their const variants qualify, but `v.begin() + 1` and repeated calls such as `next().end()` do not.
- The check skips `std::min_element` and `std::max_element` with explicit template arguments. Even specifying only the iterator type can change which comparator overload runs.
- An iterator-based comparator must meet the ranges algorithm's constraints. For example, a result with only an explicit conversion to `bool` does not qualify. Replacing `v.cbegin()` or `std::begin<int const>(items)` with the underlying range can expose mutable elements to a comparator or projection. The check skips calls that could then select a different overload, even through `std::ref` or `std::cref`.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Member projections](aobus-modernize-use-ranges-projection.md) · [Test fixture](../../../../test/algorithm/aobus-modernize-use-ranges-min-max.cpp)
