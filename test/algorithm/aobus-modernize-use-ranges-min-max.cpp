// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <set>
#include <vector>

using Values = std::vector<int>;
bool less(int, int);
namespace other
{
  Values::iterator min_element(Values::iterator, Values::iterator);
} // namespace other

#define MIN_OF(v) (*std::min_element(v.begin(), v.end()))
#define MIN_ARGS v.begin(), v.end(), less

void test(Values& v, Values& w)
{
  // warn: use std::ranges::min instead of dereferencing min_element
  auto low = *std::min_element(v.begin(), v.end());
  // warn: use std::ranges::max instead of dereferencing max_element
  auto high = *std::max_element(v.begin(), v.end());
  // warn: use std::ranges::min instead of dereferencing min_element
  auto compared = *std::min_element(v.begin(), v.end(), less);
  // warn: use std::ranges::min instead of dereferencing min_element
  auto withMacro = *std::min_element(MIN_ARGS);

  auto it = std::min_element(v.begin(), v.end());
  auto partial = *std::min_element(v.begin() + 1, v.end() - 1);
  auto custom = *other::min_element(v.begin(), v.end());
  auto mixed = *std::min_element(v.begin(), w.end());
  auto fromMacro = MIN_OF(v);
  auto const& ref = *std::max_element(v.begin(), v.end());
  auto nested = *std::next(std::min_element(v.begin(), v.end()));
  *std::min_element(v.begin(), v.end()) = 0;
}

// In the MSVC STL, set inherits begin() and end() from its tree implementation.
void inherited(std::set<int> const& values, std::set<int> const& other)
{
  // warn: use std::ranges::min instead of dereferencing min_element
  int low = *std::min_element(values.begin(), values.end());
  int mixed = *std::max_element(values.begin(), other.end());
}

int maximum(std::array<int, 4> const& v)
{
  // warn: use std::ranges::max instead of dereferencing max_element
  return *std::max_element(v.begin(), v.end());
}

int& reference(Values& v)
{
  return *std::min_element(v.begin(), v.end());
}

struct Series
{
  Values values, others;
  double samples[4];

  int highest() const
  {
    // warn: use std::ranges::max instead of dereferencing max_element
    return *std::max_element(values.begin(), values.end());
  }
  int mismatched() const { return *std::max_element(values.begin(), others.end()); }
};

struct Text
{
  char text[8];
  bool operator<(Text const&) const;
};
struct Unknown
{
  int* begin() const;
  int* end() const;
};
struct Proxy
{
  Series* operator->() const;
};
Values& next();
using Table = int[3];
#define CHECK(value)                                                                                                   \
  [&]                                                                                                                  \
  {                                                                                                                    \
    int result = value;                                                                                                \
    return result;                                                                                                     \
  }()
#define LOWEST(first, last) *std::min_element(first, last)

void ranges(Series& a, Series& b, Table const& table, std::vector<Text> const& texts, Unknown unknown, Proxy proxy)
{
  // warn: use std::ranges::max instead of dereferencing max_element
  int field = *std::max_element(a.values.begin(), a.values.end());
  int other = *std::max_element(a.values.begin(), b.values.end());
  // warn: use std::ranges::min instead of dereferencing min_element
  int constant = *std::min_element(a.values.cbegin(), a.values.cend());
  // warn: use std::ranges::min instead of dereferencing min_element
  int mixed = *std::min_element(std::cbegin(a.values), a.values.cend());
  // warn: use std::ranges::max instead of dereferencing max_element
  auto array = *std::max_element(std::begin(table), std::end(table));
#if __cplusplus >= 202002L
  // warn: use std::ranges::max instead of dereferencing max_element
  auto sample = *std::max_element(std::ranges::begin(a.samples), std::ranges::end(a.samples));

  // warn: use std::ranges::max instead of dereferencing max_element
  int whole = *std::ranges::max_element(table);
  // warn: use std::ranges::min instead of dereferencing min_element
  auto compared = *std::ranges::min_element(a.values, less);
  // warn: use std::ranges::max instead of dereferencing max_element
  int iterators = *std::ranges::max_element(a.values.begin(), a.values.end());
  int part = *std::ranges::max_element(a.values.begin() + 1, a.values.end());
#endif

  // warn: use std::ranges::max instead of dereferencing max_element
  int braced{*std::max_element(a.values.begin(), a.values.end())};
  // warn: use std::ranges::max instead of dereferencing max_element
  int copied = {*std::max_element(a.values.begin(), a.values.end())};
  // warn: use std::ranges::max instead of dereferencing max_element
  int direct(*std::max_element(a.values.begin(), a.values.end()));
  // warn: use std::ranges::max instead of dereferencing max_element
  int argument = CHECK(*std::max_element(a.values.begin(), a.values.end()));
  int body = LOWEST(a.values.begin(), a.values.end());

  // These calls may not name the same range, or its elements may not be cheap to copy.
  int called = *std::max_element(next().begin(), next().end());
  int arrow = *std::max_element(proxy->values.begin(), proxy->values.end());
  int custom = *std::max_element(unknown.begin(), unknown.end());
  Text text = *std::max_element(texts.begin(), texts.end());
  int const& reference{*std::max_element(a.values.begin(), a.values.end())};
}

template<class T>
int highest(std::vector<T> const& values)
{
  // Another instantiation could copy a class only to convert it.
  return *std::max_element(values.begin(), values.end());
}
template int highest(std::vector<int> const&);

struct Checked
{
  bool value;
  constexpr explicit operator bool() const { return value; }
};
struct ByExplicitBool
{
  Checked operator()(int a, int b) const { return {a < b}; }
};
struct ByConst
{
  constexpr bool operator()(int const& a, int const& b) const { return a < b; }
  constexpr bool operator()(int& a, int& b) const { return a > b; }
};
#if __cplusplus >= 202002L
// Explicit template arguments can convert the comparator or change which overload it calls.
struct Ascending
{
  constexpr bool operator()(int a, int b) const { return a < b; }
};
struct Descending
{
  constexpr Descending(Ascending) {}
  constexpr Checked operator()(int a, int b) const { return {a > b}; }
};
constexpr bool explicitArguments()
{
  int items[] = {1, 2};
  int converted = *std::min_element<int*, Descending>(std::begin(items), std::end(items), Ascending{});
  int constant = *std::min_element<int const*>(std::begin(items), std::end(items), ByConst{});
  return converted == 2 && std::ranges::min(items, Ascending{}) == 1 && constant == 1 &&
         std::ranges::min(items, ByConst{}) == 2;
}
static_assert(explicitArguments());

constexpr bool wrappedComparators()
{
  int items[] = {1, 2};
  ByConst compare;
  int wrapped = *std::min_element(std::cbegin(items), std::cend(items), std::ref(compare));
  int ranges = *std::ranges::min_element(std::cbegin(items), std::cend(items), std::cref(compare));
  int bound = *std::min_element(std::cbegin(items), std::cend(items), std::bind_front(compare));
  int constant = *std::min_element(std::begin<const int>(items), std::end<const int>(items), compare);
  // warn: use std::ranges::min instead of dereferencing min_element
  int mutableItems = *std::min_element(std::begin<int>(items), std::end<int>(items), std::ref(compare));
  // warn: use std::ranges::min instead of dereferencing min_element
  int byValue = *std::min_element(std::begin<const int>(items), std::end<const int>(items), Ascending{});
  return wrapped == 1 && ranges == 1 && bound == 1 && constant == 1 && byValue == 1 && mutableItems == 2 &&
         std::ranges::min(items, std::ref(compare)) == 2 && std::ranges::min(items, std::cref(compare)) == 2 &&
         std::ranges::min(items, std::bind_front(compare)) == 2;
}
static_assert(wrappedComparators());
#endif
struct ConstOnly
{
  bool operator()(int const& a, int const& b) const { return a < b; }
  bool operator()(int&, int&) const = delete;
};
struct ByValue
{
  int operator()(int a, int const& b) const { return a < b; }
};
Checked checkedLess(int, int);

// ranges::min needs a result that converts to bool, and shows a mutable range to the comparator as such.
void comparators(Values& v, Values const& constant)
{
  int explicitBool = *std::min_element(v.begin(), v.end(), ByExplicitBool{});
  int explicitFunction = *std::min_element(v.begin(), v.end(), checkedLess);
  int explicitLambda = *std::min_element(v.begin(), v.end(), [](int a, int b) { return Checked{a < b}; });
  int explicitGeneric = *std::min_element(v.begin(), v.end(), [](auto a, auto b) { return Checked{a < b}; });
  int overloaded = *std::min_element(v.cbegin(), v.cend(), ByConst{});
  int deduced = *std::max_element(v.cbegin(), v.cend(), [](auto& a, auto& b) { return a < b; });
  // warn: use std::ranges::min instead of dereferencing min_element
  int byValue = *std::min_element(v.cbegin(), v.cend(), ByValue{});
  // warn: use std::ranges::max instead of dereferencing max_element
  int function = *std::max_element(v.cbegin(), v.cend(), less);
  // warn: use std::ranges::max instead of dereferencing max_element
  int wrapped = *std::max_element(v.cbegin(), v.cend(), std::ref(less));
  // warn: use std::ranges::max instead of dereferencing max_element
  int pointer = *std::max_element(v.cbegin(), v.cend(), &less);
  // warn: use std::ranges::max instead of dereferencing max_element
  int standard = *std::max_element(v.cbegin(), v.cend(), std::greater<>{});
  // warn: use std::ranges::max instead of dereferencing max_element
  int lambda = *std::max_element(v.cbegin(), v.cend(), [](auto a, auto const& b) { return a < b; });
  // warn: use std::ranges::min instead of dereferencing min_element
  int mutableRange = *std::min_element(v.begin(), v.end(), ByConst{});
  // warn: use std::ranges::min instead of dereferencing min_element
  int constantRange = *std::min_element(constant.begin(), constant.end(), ByConst{});
  // indirect_strict_weak_order also checks mutable references, even for a const range.
  int rejected = *std::min_element(constant.begin(), constant.end(), ConstOnly{});
  int rejectedMax = *std::max_element(constant.begin(), constant.end(), ConstOnly{});
  // warn: use std::ranges::max instead of dereferencing max_element
  int acceptedMax = *std::max_element(constant.begin(), constant.end(), ByConst{});
#if __cplusplus >= 202002L
  auto const project = [](auto& a) { return -a; };
  int projected = *std::ranges::min_element(v.cbegin(), v.cend(), {}, project);
  // warn: use std::ranges::min instead of dereferencing min_element
  int whole = *std::ranges::min_element(v, {}, project);
  // warn: use std::ranges::min instead of dereferencing min_element
  int ordinary = *std::ranges::min_element(v.cbegin(), v.cend());
#endif
}

// ranges::min reads the elements another number of times.
void registers(std::array<int volatile, 2>& control, int volatile (&data)[2])
{
  int lowest = *std::min_element(control.begin(), control.end());
  int highest = *std::max_element(std::begin(data), std::end(data));
#if __cplusplus >= 202002L
  int whole = *std::ranges::max_element(data);
  int field = *std::ranges::max_element(control);
#endif
}
