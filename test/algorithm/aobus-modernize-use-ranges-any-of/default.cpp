// SPDX-License-Identifier: MIT

#include "algorithm/range-end.h"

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

template<class Range>
constexpr bool supportsFindIf =
  requires(Range const& values) { std::ranges::find_if(values, nonzero) != values.end(); };
static_assert(supportsFindIf<Values> && !supportsFindIf<int[2]>);
static_assert(requires(int const (&values)[2]) { std::ranges::any_of(values, nonzero); });

template<class Range>
  requires supportsFindIf<Range>
bool hasNonzero(Range const& values)
{
  // warn: use std::ranges::any_of instead of std::ranges::find_if != end()
  return std::ranges::find_if(values, nonzero) != values.end();
}
template bool hasNonzero(Values const&);

// A container can inherit end() from its implementation base.
struct Inherited : CustomRange {};
bool searchInherited(Inherited const& values, Inherited const& other)
{
  (void)(std::ranges::find_if(values, nonzero) != other.end());
  // warn: use std::ranges::any_of instead of std::ranges::find_if != end()
  return std::ranges::find_if(values, nonzero) != values.end();
}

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

namespace mixed
{
  struct Row { int id; };
  using Rows = std::vector<Row>;
  constexpr bool operator!=(Rows::iterator const&, Rows::const_iterator const&) { return true; }
  constexpr bool emptySearch()
  {
    Rows rows;
    return std::ranges::find_if(rows, nonzero, &Row::id) != std::end<Rows const>(rows) &&
           !std::ranges::any_of(rows, nonzero, &Row::id);
  }
  static_assert(emptySearch());
} // namespace mixed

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

constexpr auto isTwo = [](int value) { return value == 2; };
static_assert(!(std::ranges::find_if(items, isTwo, &Element::value) != items->end()));
static_assert(std::ranges::any_of(items, isTwo, &Element::value));
static_assert(!(std::ranges::find_if(bounded, isTwo) != bounded.end()));
static_assert(std::ranges::any_of(bounded, isTwo));
static_assert(!(std::ranges::find_if(sliced, isTwo) != sliced.end()));
static_assert(std::ranges::any_of(sliced, isTwo));

constexpr auto isThree = [](int value) { return value == 3; };
static_assert(converting.end() != std::ranges::find_if(converting, isThree));
static_assert(wrapping.end() != std::ranges::find_if(wrapping, isThree));
static_assert(direct.end() != std::ranges::find_if(direct, isThree));
static_assert(indirect.end() != std::ranges::find_if(indirect, isThree));
static_assert(!std::ranges::any_of(converting, isThree));
static_assert(!std::ranges::any_of(wrapping, isThree));
static_assert(!std::ranges::any_of(direct, isThree));
static_assert(!std::ranges::any_of(indirect, isThree));
// warn: use std::ranges::any_of instead of std::ranges::find_if != end()
static_assert(std::ranges::find_if(plain, isTwo) != plain.end());

static_assert(std::sentinel_for<Limit, int const*>);
static_assert((std::ranges::find_if(limited, isTwo) != limited.end()).result);
static_assert(&(std::ranges::find_if(limited, isTwo) == limited.end()) == &Limit::answers[0]);
// warn: use std::ranges::any_of instead of std::ranges::find_if != end()
static_assert(limited.end() != std::ranges::find_if(limited, isTwo));

static_assert(std::ranges::find_if(prefix, isTwo) == prefix.end());
static_assert(std::ranges::any_of(prefix, isTwo));

static_assert(std::ranges::find_if(convertible, isTwo) == convertible.end());
static_assert(std::ranges::any_of(convertible, isTwo));
static_assert(std::ranges::find_if(wrapped, isTwo) == wrapped.end());
static_assert(std::ranges::any_of(wrapped, isTwo));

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

template<class... Ranges>
constexpr bool allHaveTwo(Ranges const&... ranges)
{
  return ((std::ranges::find_if(ranges, isTwo) != ranges.end()) && ...);
}
static_assert(!allHaveTwo(preferred, prefix));

// Each search qualifies by itself, but one spelling cannot mean both any_of and !all_of.
template<auto&... search>
bool differentSearches(Values const& range)
{
  return ((search(range, isTwo) != range.end()) && ...);
}
template<auto&... search>
bool sameSearches(Values const& range)
{
  // warn: use std::ranges::any_of instead of std::ranges::find_if != end()
  return ((search(range, isTwo) != range.end()) && ...);
}
template bool differentSearches<std::ranges::find_if, std::ranges::find_if_not>(Values const&);
template bool sameSearches<std::ranges::find_if, std::ranges::find_if>(Values const&);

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
