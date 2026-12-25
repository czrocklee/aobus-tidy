// SPDX-License-Identifier: MIT

#include <algorithm>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <ranges>
#include <vector>

using Values = std::vector<int>;

namespace other
{
  auto end(Values const& values)
  {
    return values.begin();
  }
} // namespace other

struct CustomRange
{
  int data[2]{0, 1};
  constexpr auto begin() const { return data; }
  constexpr auto end() const { return data + 2; }
  constexpr auto cend() const { return data + 1; }
};

constexpr CustomRange range;
constexpr auto nonzero = [](int i) { return i != 0; };
static_assert(std::ranges::find_if(range, nonzero) == range.cend());
static_assert(!std::ranges::none_of(range, nonzero));

struct Truncated : CustomRange
{
  constexpr auto end() const { return data + 1; }
};

constexpr Truncated truncated;
static_assert(std::ranges::find_if(truncated, nonzero) != truncated.CustomRange::end());
static_assert(!std::ranges::any_of(truncated, nonzero));

struct DeviceRange
{
  int* begin() volatile;
  int* end() volatile;
};

bool poll(DeviceRange volatile& device)
{
  return std::ranges::find_if(device, nonzero) != device.end();
}

Values const& next();

#define FOUND(v, p) (std::ranges::find_if(v, p) != v.end())

void test(Values const& values, Values const& different)
{
  auto positive = [](int x) { return x > 0; };
  // warn at std::ranges::find_if: use std::ranges::any_of instead of std::ranges::find_if != end()
  (void)(std::ranges::find_if(values, positive) != values.end());
  // warn at std::ranges::end: use std::ranges::none_of instead of std::ranges::find_if == end()
  (void)(std::ranges::end(values) == std::ranges::find_if(values, positive));
  // warn: use std::ranges::all_of instead of std::ranges::find_if_not == end()
  (void)(std::ranges::find_if_not(values, positive) == std::end(values));
  // warn: use !std::ranges::all_of instead of std::ranges::find_if_not != end()
  (void)(std::ranges::find_if_not(values, positive) != values.cend());

  (void)(std::ranges::find_if(values, positive) != different.end());
  (void)(std::ranges::find_if(values, positive) != other::end(values));
  (void)(std::ranges::find_if(next(), positive) != next().end());
  (void)(std::ranges::find_if(values.begin(), values.end(), positive) != values.end());
  // warn: use std::ranges::any_of instead of std::ranges::find_if != end()
  (void)(std::ranges::find_if(values, positive, std::identity{}) != values.end());
  (void)FOUND(values, positive);
  // NOLINTNEXTLINE(aobus-modernize-use-ranges-any-of)
  (void)(std::ranges::find_if(values, positive) != values.end());
}

struct Store
{
  Values items;
  bool hasItems() const
  {
    // warn: use std::ranges::any_of instead of std::ranges::find_if != end()
    return std::ranges::find_if(items, nonzero) != this->items.end();
  }
};

struct Holder
{
  Store first, second;
};

struct Proxy
{
  Store const* operator->() const;
};

Store const& nextStore();

template <class T> bool all(std::vector<T> const& v)
{
  // warn: use std::ranges::all_of instead of std::ranges::find_if_not == end()
  return std::ranges::find_if_not(v, nonzero) == v.end();
}

void paths(Holder const& a, Holder const& b, Proxy proxy)
{
  // warn: use std::ranges::none_of instead of std::ranges::find_if == end()
  (void)(std::end(a.first.items) == std::ranges::find_if(a.first.items, nonzero));
  (void)(std::ranges::find_if(a.first.items, nonzero) != b.first.items.end());
  (void)(std::ranges::find_if(a.first.items, nonzero) != a.second.items.end());
  (void)(std::ranges::find_if(proxy->items, nonzero) != proxy->items.end());
  (void)(std::ranges::find_if(nextStore().items, nonzero) != nextStore().items.end());

  auto const& [items] = a.first;
  // warn: use std::ranges::any_of instead of std::ranges::find_if != end()
  (void)(std::ranges::find_if(items, nonzero) != std::ranges::end(items));
  auto check = [](auto const& v)
  {
    // warn: use !std::ranges::all_of instead of std::ranges::find_if_not != end()
    return std::ranges::find_if_not(v, nonzero) != v.end();
  };
  (void)check(items);
  (void)all(items);
  (void)all(std::vector<short>{});
}

#define CHECK(condition) static_cast<void>((condition) ? 0 : 1)
#define OUTER(condition) CHECK(condition)
#define EQUAL(a, b) CHECK((a) == (b))
#define IS_END(it) CHECK(it == v.end())

void iterators(std::list<int>& list, std::map<int, int>& map, Values& v, std::list<int>& other)
{
  // The search result converts to a const_iterator.
  // warn: use std::ranges::any_of instead of std::ranges::find_if != end()
  (void)(std::ranges::find_if(list, nonzero) != list.cend());
  // warn: use std::ranges::none_of instead of std::ranges::find_if == end()
  (void)(list.cend() == std::ranges::find_if(list, nonzero));
  // warn: use std::ranges::any_of instead of std::ranges::find_if != end()
  (void)(std::ranges::find_if(map, nonzero, &std::pair<int const, int>::second) != map.cend());
  (void)(std::ranges::find_if(list, nonzero) != other.cend());

  // warn: use std::ranges::any_of instead of std::ranges::find_if != end()
  CHECK(std::ranges::find_if(v, nonzero) != v.end());
  // warn: use std::ranges::none_of instead of std::ranges::find_if == end()
  OUTER(std::ranges::find_if(v, nonzero) == v.end());
  EQUAL(std::ranges::find_if(v, nonzero), v.end());
  IS_END(std::ranges::find_if(v, nonzero));
}

// A search calls the free end() if the member does not return a sentinel.
struct Prefix
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  struct Point
  {
    int const* position;
    Point() = delete;
    constexpr Point(int const* pointer)
      : position{pointer}
    {
    }
    constexpr operator int const*() const { return position; }
  };
  constexpr Point end() const { return data + 1; }
  friend constexpr int const* end(Prefix const& prefix) { return prefix.data + 3; }
};
constexpr Prefix prefix;
constexpr auto isTwo = [](int value) { return value == 2; };
static_assert(std::ranges::find_if(prefix, isTwo) == prefix.end());
static_assert(std::ranges::any_of(prefix, isTwo));
