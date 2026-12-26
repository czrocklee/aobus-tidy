# aobus-modernize-use-erase-if

In C++20 and later, prefer `std::erase` for removing a value and `std::erase_if` for removing elements that satisfy a predicate. Each replaces a full erase-remove statement with one call, without repeating the container or its endpoints.

## Examples

```cpp
#include <algorithm>
#include <vector>

bool negative(int n) { return n < 0; }

void clean(std::vector<int>& v) {
  v.erase(std::remove(v.begin(), v.end(), 0), v.end());
  v.erase(std::remove_if(v.begin(), v.end(), negative), v.end());
}

void cleanDirect(std::vector<int>& v) {
  std::erase(v, 0);
  std::erase_if(v, negative);
}

auto eraseZeros(std::vector<int>& v) {
  // Keep the member call: it returns an iterator, not a count.
  return v.erase(std::remove(v.begin(), v.end(), 0), v.end());
}
```

The check recognizes discarded results, including explicit casts to `void` and statements in unbraced branches and loop bodies. It skips results used in initializers, conditions or returns.

## When the check stays silent

- Only `std::vector`, `std::deque` and `std::basic_string` qualify. On a list, erasing matching nodes is not the same as moving surviving values forward and erasing the tail.
- The first argument to the member `erase` must directly call the three-argument `std::remove` or `std::remove_if`. Explicit template arguments can force a conversion. For example, `std::remove<It, int>(first, last, 1.5)` searches for `1`, but `std::erase(v, 1.5)` would compare elements with `1.5`. Take care with upstream `modernize-use-ranges` as well: in LLVM 23.1.3 a range conversion can drop an explicit template argument and its conversion.
- The receiver and all three endpoints must refer to the same stable object. Member, `std` and `std::ranges` accessors are recognized, including a final `v.cend()`. Partial ranges, mismatched field paths, repeated function calls and overloaded `operator->` are excluded.
- A macro can receive the whole call as an argument, but the check skips `erase` calls supplied by the macro body.
- The same advice must fit every instantiation in the translation unit, including each element of a pack expansion. One vector does not qualify a whole pack of containers for `std::erase`.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Test fixture](../../../../test/algorithm/aobus-modernize-use-erase-if.cpp)
