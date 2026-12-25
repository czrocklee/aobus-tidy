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

template<class T>
bool all(std::vector<T> const& v)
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

// The free end() can also take an object that the range converts to.
struct View
{
  int const* last;
};
constexpr int const* end(View view)
{
  return view.last;
}
struct Convertible
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  constexpr Prefix::Point end() const { return data + 1; }
  constexpr operator View() const { return {data + 3}; }
};
struct Sentinel
{
  int const* last;
  constexpr Sentinel(struct Wrapped const& range);
};
struct Wrapped
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  constexpr Prefix::Point end() const { return data + 1; }
};
constexpr Sentinel::Sentinel(Wrapped const& wrapped)
  : last{wrapped.data + 3}
{
}
constexpr int const* end(Sentinel sentinel)
{
  return sentinel.last;
}
constexpr Convertible convertible;
constexpr Wrapped wrapped;
static_assert(std::ranges::find_if(convertible, isTwo) == convertible.end());
static_assert(std::ranges::any_of(convertible, isTwo));
static_assert(std::ranges::find_if(wrapped, isTwo) == wrapped.end());
static_assert(std::ranges::any_of(wrapped, isTwo));

// Only one of the functions called end() returns the end that the search uses.
struct Overlaid
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  constexpr int const* end() const { return data + 3; }
  template<int Size>
  constexpr int const* end() const
  {
    return data + Size;
  }
};
struct Dispatching
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  virtual constexpr int const* end() const { return data + 3; }
};
struct Shortened : Dispatching
{
  constexpr int const* end() const override { return data + 1; }
};
constexpr Overlaid overlaid;
constexpr Shortened shortened;
constexpr Dispatching const& dispatching = shortened;
static_assert(std::ranges::find_if(overlaid, isTwo) == overlaid.end<1>());
static_assert(!std::ranges::none_of(overlaid, isTwo));
static_assert(std::ranges::find_if(dispatching, isTwo) != dispatching.Dispatching::end());
static_assert(!std::ranges::any_of(dispatching, isTwo));
// warn: use std::ranges::any_of instead of std::ranges::find_if != end()
static_assert(std::ranges::find_if(overlaid, isTwo) != overlaid.end());
// warn: use std::ranges::any_of instead of std::ranges::find_if != end()
static_assert(std::ranges::find_if(overlaid, isTwo) != std::end(overlaid));
// warn: use std::ranges::none_of instead of std::ranges::find_if == end()
static_assert(std::ranges::find_if(dispatching, isTwo) == dispatching.end());

// Both forms read the volatile elements up to the first match.
bool pollStatus(std::vector<int>& registers)
{
  auto status = std::views::transform(registers, [](int& value)->int volatile& { return value; });
  // warn: use std::ranges::any_of instead of std::ranges::find_if != end()
  return std::ranges::find_if(status, nonzero) != status.end();
}

// The search prefers a member that returns a sentinel to any free end().
struct Preferred
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  constexpr int const* end() const { return data + 3; }
  friend constexpr int const* end(Preferred const& range) { return range.data + 1; }
};
struct Mutable
{
  int data[3]{1, 2, 3};
  constexpr int* begin() { return data; }
  constexpr int* end() { return data + 3; }
  constexpr int const* begin() const { return data; }
  constexpr int const* end() const { return data + 1; }
};
constexpr Preferred preferred;
constexpr bool findsInMutable()
{
  Mutable range;
  return std::ranges::find_if(range, isTwo) != std::cend(range);
}
static_assert(!findsInMutable());

// An advice for a template must hold for each of its instantiations.
template<class Range>
constexpr bool isMissing(Range const& range)
{
  return std::ranges::find_if(range, isTwo) == range.end();
}
template<class Range>
constexpr bool isAbsent(Range const& range)
{
  // warn: use std::ranges::none_of instead of std::ranges::find_if == end()
  return std::ranges::find_if(range, isTwo) == range.end();
}
static_assert(isMissing(prefix) && !isMissing(preferred) && !isMissing(overlaid));
static_assert(!isAbsent(preferred) && !isAbsent(overlaid));
// warn: use std::ranges::any_of instead of std::ranges::find_if != end()
static_assert(std::ranges::find_if(preferred, isTwo) != preferred.end());
// warn: use std::ranges::any_of instead of std::ranges::find_if != end()
static_assert(std::ranges::find_if(preferred, isTwo) != std::cend(preferred));

struct Finder
{
  template<class Range, class Predicate>
  auto operator()(Range const& range, Predicate const&) const
  {
    return range.begin();
  }
};
template<class Search>
bool searches(Values const& values, Search const& search)
{
  return search(values, isTwo) == values.end();
}
bool searchWithBoth(Values const& values)
{
  return searches(values, std::ranges::find_if) || searches(values, Finder{});
}
