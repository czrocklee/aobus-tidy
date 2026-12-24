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
