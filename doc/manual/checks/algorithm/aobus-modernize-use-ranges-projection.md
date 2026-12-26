# aobus-modernize-use-ranges-projection

In C++20 and later, pass a member pointer directly as the predicate or unary `transform` operation when a lambda just reads a field or calls a const method. For ordering by a field, use the member pointer as a projection with `std::ranges::less`.

## Examples

```cpp
#include <algorithm>
#include <functional>
#include <iterator>
#include <vector>

struct Row {
  int rank;
  bool valid() const { return rank > 0; }
};

bool prepare(std::vector<Row>& rows) {
  std::ranges::sort(rows, [](Row const& a, Row const& b) { return a.rank < b.rank; });
  return std::ranges::all_of(rows, [](Row const& row) { return row.valid(); });
}

bool prepareDirect(std::vector<Row>& rows) {
  std::ranges::sort(rows, std::ranges::less{}, &Row::rank);
  return std::ranges::all_of(rows, &Row::valid);
}

void appendRanks(std::vector<Row> const& rows, std::vector<int>& ranks) {
  std::ranges::transform(rows, std::back_inserter(ranks), &Row::rank);
}

bool inTopTen(std::vector<Row> const& rows) {
  // The lambda does more than read the field.
  return std::ranges::any_of(rows, [](Row const& row) { return row.rank <= 10; });
}
```

`all_of` invokes `&Row::valid` on each row it tests. A pointer to a boolean field works the same way. Neither case needs a separate projection. In `sort`, the comparison takes two values, so `&Row::rank` selects the value from each row for `std::ranges::less` to compare.

## Which calls qualify

The check examines range overloads of these `std::ranges` algorithms when no projection is already written:

- `any_of`, `all_of`, `none_of`, `find_if`, `find_if_not`, `count_if` and unary `transform`: the lambda returns a field or the result of a zero-parameter const method.
- `sort`, `stable_sort`, `is_sorted`, `min_element` and `max_element`: the lambda compares the same arithmetic field with `<` in parameter order. The algorithm must accept `std::ranges::less` with the member pointer. An unscoped enumeration can qualify, but not one with a deleted `operator==`.

## When the check stays silent

The lambda must have no captures and a single return statement. Its parameters must be explicit const lvalue references to the element type of a recognized standard container, span, string view, initializer list or built-in array. Generic lambdas, conversions from a different element type, lambdas supplied by macro bodies and matches found only in template instantiations are excluded.

The algorithm must be able to invoke the member pointer. A lambda can access a member through a private or ambiguous base where the algorithm cannot. A derived class may need to spell a protected member pointer as `&Derived::field`. If that name selects a different field from `row.Base::field`, the check stays silent.

The check also skips:

- Bit-fields, reference members and packed fields. Invoking a member pointer can bind a reference to a field that is not suitably aligned.
- Overloaded methods, member function templates, immediate (`consteval`) functions and standard library methods. An explicitly qualified virtual call such as `row.Base::test()` also stays unchanged: a member pointer would restore virtual dispatch.
- Parameters that add `volatile` access, and `noexcept` lambdas that call a potentially throwing method. Removing such a lambda could remove a volatile read or let an exception propagate instead of terminating the program.
- Lambdas that copy a class-type field or change the qualifiers of a class result. For example, a lambda that deduces `Answer` from a method returning `Answer const` can select a different conversion to `bool`.

For `transform`, a field or reference-returning method can pass a reference where the lambda returned a copy, selecting a different assignment overload. The check resolves `*output` and requires a known scalar destination, such as a number, pointer or enumeration. For insertion into a container it also requires the standard allocator: a custom allocator can distinguish a copy from a move. A method returning by value does not have these output restrictions.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Predicate searches](aobus-modernize-use-ranges-any-of.md) · [Minimum and maximum values](aobus-modernize-use-ranges-min-max.md) · [Test fixture](../../../../test/algorithm/aobus-modernize-use-ranges-projection/default.cpp)
