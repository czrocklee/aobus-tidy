// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include <algorithm>
#include <array>
#include <iterator>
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
#define CHECK(value) [&] { int result = value; return result; }()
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

template <class T> int highest(std::vector<T> const& values)
{
  // Another instantiation could copy a class only to convert it.
  return *std::max_element(values.begin(), values.end());
}
template int highest(std::vector<int> const&);
