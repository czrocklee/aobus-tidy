// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include "algorithm/range-end.h"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <functional>
#include <istream>
#include <iterator>
#include <list>
#include <memory>
#include <ranges>
#include <span>
#include <type_traits>
#include <vector>

using Values = std::vector<int>;
Values const& next();
Values::const_iterator legend(Values const&);
namespace other
{
  Values::const_iterator end(Values const&);
  Values::const_iterator find(Values const&, int);
} // namespace other

#define COUNT(v, n) std::ranges::count(v, n)
#define COUNT_ARGS v, 6

void test(Values const& v, Values const& w, std::istream& input)
{
  // warn at std::ranges::find: use std::ranges::contains instead of std::ranges::find != end
  (void)(std::ranges::find(v, 5) != v.end());
  // warn at std::ranges::find: use !std::ranges::contains instead of std::ranges::find == end
  (void)(std::ranges::find(v, 6) == std::ranges::end(v));
  // warn: use std::ranges::contains instead of std::ranges::find != end
  (void)(std::ranges::find(v, 7) != std::end(v));
  // warn: use std::ranges::contains instead of std::ranges::find != end
  (void)(std::ranges::find(v, 9) != v.cend());
  // warn: use !std::ranges::contains instead of std::ranges::find == end
  (void)(std::ranges::end(v) == std::ranges::find(v, 5));

#if __cplusplus >= 202302L
  (void)std::ranges::contains(v, 8);
#endif
  (void)(std::ranges::find(v, 5) != legend(v));
  (void)(std::ranges::find(v, 5) != other::end(v));
  (void)(std::ranges::find(v, 5) != w.end());
  (void)(std::ranges::find(next(), 5) != next().end());
  (void)(std::ranges::find(v.begin(), v.end(), 5) != v.end());
  (void)(other::find(v, 5) != v.end());

  // warn: use std::ranges::contains instead of std::ranges::count > 0
  (void)(std::ranges::count(v, 5) > 0);
  // warn: use std::ranges::contains instead of std::ranges::count != 0
  (void)(std::ranges::count(v, 6) != 0);
  // warn: use !std::ranges::contains instead of std::ranges::count == 0
  (void)(std::ranges::count(v, 7) == 0);
  // warn: use !std::ranges::contains instead of std::ranges::count == 0
  (void)(0 == std::ranges::count(v, 6));
  // warn: use std::ranges::contains instead of std::ranges::count != 0
  (void)(0 != std::ranges::count(v, 7));
  // warn: use !std::ranges::contains instead of std::ranges::count == 0
  (void)(std::ranges::count(COUNT_ARGS) == 0);

  auto total = std::ranges::count(v, 8);
  (void)(total > 0);
  (void)(COUNT(v, 5) > 0);
  (void)(0 > std::ranges::count(v, 8));
  (void)(0 < std::ranges::count(v, 9));
  auto stream = std::views::istream<int>(input);
  (void)(std::ranges::count(stream, 5) > 0);
  auto consume = [](auto& r) { return std::ranges::count(r, 5) != 0; };
  (void)consume(stream);
  (void)(std::ranges::count(v.begin(), v.end(), 5) > 0);
}

std::identity makeIdentity();
void identities(Values const& v)
{
  // warn: use std::ranges::contains; omit the identity projection
  (void)(std::ranges::find(v, 5, std::identity{}) != v.end());
  // warn: use std::ranges::contains; omit the identity projection
  (void)(std::ranges::count(v, 5, std::identity{}) > 0);
  // warn: use std::ranges::contains; keep the projection
  (void)(std::ranges::find(v, 5, makeIdentity()) != v.end());
  (void)(std::ranges::count(v, 5, makeIdentity()) > 0);
}

struct Key
{
  operator int() const;
};

struct Checked
{
  int value;
  bool operator==(Checked const& other) const
  {
    if (value < 0 || other.value < 0) throw value;
    return value == other.value;
  }
};

enum class State { ready, busy };
bool operator==(State, State);

void comparisons(std::vector<Checked> const& checked, Values const& values, Key key, std::vector<State> const& states)
{
  // With {{1}, {-1}}, only count reaches the throwing comparison.
  (void)(std::ranges::count(checked, Checked{1}) > 0);
  (void)(std::ranges::count(checked, Checked{1}, std::identity{}) != 0);
  // warn: use std::ranges::contains instead of std::ranges::find != end
  (void)(std::ranges::find(checked, Checked{1}) != checked.end());
  (void)(std::ranges::count(states, State::ready) == 0);
  (void)(std::ranges::count(values, key) > 0);

  auto has = [&](auto const& value) { return std::ranges::count(values, value) > 0; };
  (void)has(1L);
  (void)has(key);
}

template<class T>
struct RawAllocator : std::allocator<T>
{
  RawAllocator() = default;
  template<class U>
  RawAllocator(RawAllocator<U> const&) noexcept {}
};

// The iterator still yields int&, but getting that reference calls the allocator pointer's operator*.
namespace allocation
{
  template<class T> struct Pointer
  {
    using value_type = std::remove_cv_t<T>;
    using element_type = T;
    using reference = std::add_lvalue_reference_t<T>;
    using pointer = Pointer;
    using difference_type = std::ptrdiff_t;
    using iterator_category = std::random_access_iterator_tag;
    using iterator_concept = std::contiguous_iterator_tag;

    T* data{};
    Pointer() = default;
    Pointer(std::nullptr_t) noexcept;
    template<class U> requires std::is_convertible_v<U*, T*> Pointer(Pointer<U>) noexcept;
    template<class U> requires std::is_void_v<U> explicit Pointer(Pointer<U>) noexcept;
    operator T*() const noexcept;
    T* operator->() const noexcept;
    reference operator*() const noexcept requires (!std::is_void_v<T>);
    template<class U = T> static Pointer pointer_to(U&) noexcept;
    Pointer& operator++() noexcept;
    Pointer operator++(int) noexcept;
    Pointer& operator--() noexcept;
    Pointer operator--(int) noexcept;
    Pointer& operator+=(difference_type) noexcept;
    Pointer& operator-=(difference_type) noexcept;
    friend Pointer operator+(Pointer p, difference_type n) noexcept { return p += n; }
    friend Pointer operator+(difference_type n, Pointer p) noexcept { return p += n; }
    friend Pointer operator-(Pointer p, difference_type n) noexcept { return p -= n; }
  };

  template<class T> struct Allocator : RawAllocator<T>
  {
    using pointer = Pointer<T>;
    Allocator() = default;
    template<class U> Allocator(Allocator<U> const&) noexcept {}
    pointer allocate(std::size_t);
    void deallocate(pointer, std::size_t) noexcept;
  };

  using Numbers = std::vector<int, Allocator<int>>;
  static_assert(std::contiguous_iterator<Pointer<int>> && std::same_as<std::ranges::range_reference_t<Numbers>, int&>);
  void count(Numbers& numbers) { (void)(std::ranges::count(numbers, 1) > 0); }
} // namespace allocation

void elements(std::array<Key, 2> const& keys, std::vector<bool>& bits, std::array<bool, 2>& flags,
              std::vector<int, RawAllocator<int>>& numbers)
{
  (void)(std::ranges::count(keys, 1) > 0);
  (void)(std::ranges::count(bits, true) > 0);
  // warn: use std::ranges::contains instead of std::ranges::count > 0
  (void)(std::ranges::count(flags, true) > 0);
  // warn: use std::ranges::contains instead of std::ranges::count > 0
  (void)(std::ranges::count(numbers, 1) > 0);
}

namespace tracked
{
  struct Row
  {
    int id;
  };

  Row& operator*(std::vector<Row>::iterator&);
  bool operator!=(std::vector<Row>::const_iterator&, std::vector<Row>::const_iterator&);
  bool operator!=(std::vector<Row>::iterator const&, std::vector<Row>::const_iterator const&) { return true; }

  void fields(std::vector<Row>& rows, std::vector<Row> const& frozen, Row (&plain)[2])
  {
    // Explicit template arguments can select the same mixed comparison as cend().
    (void)(std::ranges::find(rows, 1, &Row::id) != rows.cend());
    (void)(std::ranges::find(rows, 1, &Row::id) != std::end<std::vector<Row> const>(rows));
    (void)(std::ranges::count(rows, 1, &Row::id) > 0);
    (void)(std::ranges::count(frozen, 1, &Row::id) > 0);
    // warn: use std::ranges::contains; keep the projection
    (void)(std::ranges::count(plain, 1, &Row::id) > 0);
  }

#ifdef __cpp_lib_ranges_as_const
  // Volatile elements rule out shortening count, but find still needs the mixed comparison check.
  using Pointers = std::span<Row* volatile>;
  constexpr bool operator!=(Pointers::iterator const&, Pointers::const_iterator const&) { return true; }
  constexpr Pointers empty;
  static_assert(std::ranges::find(empty, 3, &Row::id) != empty.cend());
#endif
} // namespace tracked

// Only a temporary search result selects these overloads, with a named or a temporary end.
namespace temporary
{
  struct Row
  {
    int id;
  };
  using Rows = std::list<Row>;
  bool operator!=(Rows::iterator&&, Rows::iterator&) { return true; }
  bool operator!=(Rows::const_iterator&&, Rows::const_iterator&&) { return true; }

  void fields(Rows& rows, Rows const& frozen)
  {
    (void)(std::ranges::count(rows, 3, &Row::id) > 0);
    (void)(std::ranges::count(frozen, 3, &Row::id) > 0);
  }
} // namespace temporary

struct Row
{
  int id;
  int volatile status;
  Key key;
  int read() const;
};
struct Entry : Row
{};
struct RowProxy
{
  Row const& operator*() const;
};

using Rows = std::vector<Row>;
void projections(Rows const& rows, Rows const& others, std::span<Entry> entries, std::span<RowProxy> proxies,
                 int volatile& status, Key key)
{
  auto read = [](Row const& row) { return row.read(); };
  // warn: use !std::ranges::contains; keep the projection
  (void)(rows.end() == std::ranges::find(rows, 5, read));
  // warn: use std::ranges::contains; keep the projection
  (void)(std::ranges::find(rows, 5, &Row::id) != rows.end());
  (void)(std::ranges::find(rows, 5, &Row::id) != others.end());
  (void)(std::ranges::find(rows.begin(), rows.end(), 5, &Row::id) != rows.end());
  (void)(std::ranges::count(rows.begin(), rows.end(), 5, &Row::id) > 0);

  // warn: use std::ranges::contains; keep the projection
  (void)(std::ranges::count(rows, 5, &Row::id) > 0);
  // warn: use !std::ranges::contains; keep the projection
  (void)(std::ranges::count(entries, 5L, &Row::id) == 0);
  (void)(std::ranges::count(rows, 5, read) > 0);
  (void)(std::ranges::count(rows, 5, &Row::read) > 0);
  (void)(std::ranges::count(proxies, 5, &Row::id) > 0);
  (void)(std::ranges::count(rows, 5, &Row::status) > 0);
  (void)(std::ranges::count(rows, status, &Row::id) > 0);
  (void)(std::ranges::count(rows, 5, &Row::key) > 0);
  (void)(std::ranges::count(rows, key, &Row::id) > 0);
}

// Both searches qualify, but only one can omit the projection.
template<class Projection>
bool projectedFind(Values const& v)
{
  return std::ranges::find(v, 5, Projection{}) != v.end();
}
template bool projectedFind<std::identity>(Values const&);
template bool projectedFind<std::negate<int>>(Values const&);

struct Store
{
  Values items, others;
  void search() const
  {
    // warn: use std::ranges::contains instead of std::ranges::find != end
    (void)(std::ranges::find(items, 1) != items.end());
    // warn: use std::ranges::contains instead of std::ranges::count > 0
    (void)(std::ranges::count(this->items, 1) > 0);
    (void)(std::ranges::find(items, 1) != others.end());
  }
};

struct Holder
{
  Store store;
};

struct Proxy
{
  Store const* operator->() const;
};

Store const& nextStore();

template<class T>
bool exists(std::vector<T> const& v, T x)
{
  // warn: use std::ranges::contains instead of std::ranges::find != end
  return std::ranges::find(v, x) != v.end();
}

void paths(Holder const& h, Holder const& other, Store const* p, Proxy proxy)
{
  // warn: use !std::ranges::contains instead of std::ranges::find == end
  (void)(std::ranges::find(h.store.items, 1) == std::ranges::end(h.store.items));
  // warn: use std::ranges::contains instead of std::ranges::find != end
  (void)(std::ranges::find(p->items, 1) != p->items.cend());
  (void)(std::ranges::find(h.store.items, 1) == other.store.items.end());
  (void)(std::ranges::find(nextStore().items, 1) != nextStore().items.end());
  (void)(std::ranges::find(proxy->items, 1) != proxy->items.end());
  (void)(std::ranges::count(proxy->items, 1) > 0);
  (void)(std::ranges::count(nextStore().items, 1) > 0);

  auto const& [items, others] = h.store;
  // warn: use std::ranges::contains instead of std::ranges::find != end
  (void)(std::ranges::find(items, 1) != items.end());
  (void)(std::ranges::find(items, 1) != others.end());
  auto empty = [](auto const& v)
  {
    // warn: use !std::ranges::contains instead of std::ranges::count == 0
    return std::ranges::count(v, 1) == 0;
  };
  (void)empty(items);
  (void)exists(items, 1);
}

using Table = int[3];

template<class Range>
constexpr bool supportsFind = requires(Range const& values) { std::ranges::find(values, 1) != values.end(); };
static_assert(supportsFind<Values> && !supportsFind<Table>);
#ifdef __cpp_lib_ranges_contains
static_assert(requires(Table const& values) { std::ranges::contains(values, 1); });
#endif
static_assert(requires(Values const& values) { std::ranges::count(values, 1) > 0; });

template<class Range>
  requires supportsFind<Range>
bool hasOne(Range const& values)
{
  // warn: use std::ranges::contains instead of std::ranges::find != end
  return std::ranges::find(values, 1) != values.end();
}
template bool hasOne(Values const&);

#define CHECK(condition) static_cast<void>((condition) ? 0 : 1)
#define POSITIVE(count) CHECK(count > 0)

void arrays(Table const& table, int const (&row)[3], int (*grid)[3], std::list<int>& list, Values& v)
{
  // warn: use std::ranges::contains instead of std::ranges::count > 0
  (void)(std::ranges::count(table, 1) > 0);
  // warn: use !std::ranges::contains instead of std::ranges::count == 0
  (void)(std::ranges::count(row, 1) == 0);
  // Only named ranges are known to be the same object.
  (void)(std::ranges::count(*grid, 1) == 0);
  // warn: use std::ranges::contains instead of std::ranges::find != end
  (void)(std::ranges::find(row, 1) != std::end(row));

  // warn: use std::ranges::contains instead of std::ranges::find != end
  (void)(std::ranges::find(list, 1) != list.cend());
  // warn: use std::ranges::contains instead of std::ranges::find != end
  (void)(std::ranges::find(list, 1) != std::end<std::list<int> const>(list));
  // warn: use std::ranges::contains instead of std::ranges::count > 0
  CHECK(std::ranges::count(v, 1) > 0);
  // warn: use !std::ranges::contains instead of std::ranges::find == end
  CHECK(std::ranges::find(v, 1) == v.end());
  POSITIVE(std::ranges::count(v, 1));
}

struct Whole
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  constexpr int const* end() const { return data + 3; }
};
constexpr Whole whole;
static_assert(!(std::ranges::find(items, Element{2}) != items->end()));
#ifdef __cpp_lib_ranges_contains
static_assert(std::ranges::contains(items, Element{2}));
#endif

constexpr auto namedEnd = bounded.end();
static_assert(std::ranges::find(bounded, 2) == bounded.end());
static_assert(std::ranges::find(bounded, 2) != namedEnd);
static_assert(std::ranges::next(converting.begin(), std::ranges::end(converting)) == converting.data + 2);
static_assert(std::ranges::find(converting, 3) != converting.end());
static_assert(std::ranges::find(wrapping, 3) != wrapping.end());
static_assert(std::ranges::find(direct, 3) != direct.end());
static_assert(std::ranges::find(indirect, 3) != indirect.end());
constexpr auto indirectEnd = indirect.end();
static_assert(!(std::ranges::find(indirect, 3) != indirectEnd));
static_assert(std::ranges::find(sliced, 2) == sliced.end());
constexpr auto slicedEnd = std::ranges::end(sliced);
static_assert(std::ranges::find(sliced, 2) != slicedEnd);
// warn: use std::ranges::contains instead of std::ranges::find != end
static_assert(std::ranges::find(plain, 2) != plain.end());

// contains can compare a temporary search result with a named sentinel using != even for an original ==.
struct MixedEnd
{
  Position last;
  friend constexpr bool operator==(Position p, MixedEnd const& s) { return p == s.last; }
  friend constexpr bool operator!=(Position&&, MixedEnd&) { return true; }
};
constexpr InheritedEnd<MixedEnd> mixed;
static_assert(std::ranges::find(mixed, 3) == mixed.end());
static_assert(!(mixed.end() != std::ranges::find(mixed, 3)));
static_assert([] {
  auto last = mixed.end();
  return std::ranges::find(mixed, 3) != last;
}());

// MSVC's contains stores the iterator in a const local. Only that comparison loses constexpr.
struct ConstResultEnd
{
  Position last;
  friend constexpr bool operator==(Position p, ConstResultEnd const& s) { return p == s.last; }
  friend constexpr bool operator!=(Position p, ConstResultEnd const& s) { return p != s.last; }
  template<class T> requires std::same_as<T, Position const&>
  friend bool operator!=(T&& p, ConstResultEnd&& s) { return p != s.last; }
};
constexpr InheritedEnd<ConstResultEnd> constResult;
static_assert(std::ranges::find(constResult, 3) == constResult.end());
static_assert(std::ranges::find(constResult, 2) != constResult.end());

static_assert((std::ranges::find(limited, 2) != limited.end()).result);
static_assert(&(std::ranges::find(limited, 2) == limited.end()) == &Limit::answers[0]);
// The reversed == returns bool, but contains would have to convert a Verdict from !=.
static_assert(limited.end() == std::ranges::find(limited, 4));
// warn: use !std::ranges::contains instead of std::ranges::find == end
static_assert(plain.end() == std::ranges::find(plain, 4));

// A loop can use the explicit conversion. Returning the same comparison as bool calls operator int instead.
struct TestResult
{
  bool value;
  constexpr explicit operator bool() const { return value; }
  operator int() const { return value; }
};
struct ProxyEnd
{
  Position last;
  friend constexpr bool operator==(Position p, ProxyEnd s) { return p == s.last; }
  friend constexpr TestResult operator!=(Position p, ProxyEnd s) { return {p != s.last}; }
};
constexpr InheritedEnd<ProxyEnd> proxyRange;
static_assert(std::sentinel_for<ProxyEnd, Position>);
static_assert(std::ranges::find(proxyRange, 3) == proxyRange.end());

static_assert(std::ranges::find(prefix, 2) == prefix.end());
static_assert(std::ranges::find(prefix, 2) != end(prefix));
// warn: use !std::ranges::contains instead of std::ranges::find == end
static_assert(std::ranges::find(whole, 4) == whole.end());
// warn: use std::ranges::contains instead of std::ranges::find != end
static_assert(std::ranges::find(prefix, 2) != std::ranges::end(prefix));

static_assert(std::ranges::find(convertible, 2) == convertible.end());
static_assert(std::ranges::find(wrapped, 2) == wrapped.end());
#ifdef __cpp_lib_ranges_contains
static_assert(std::ranges::contains(convertible, 2));
static_assert(std::ranges::contains(wrapped, 2));
#endif

static_assert(std::ranges::find(overlaid, 2) == overlaid.end<1>());
static_assert(std::ranges::find(dispatching, 2) != dispatching.Dispatching::end());
#ifdef __cpp_lib_ranges_contains
static_assert(std::ranges::contains(overlaid, 2));
static_assert(!std::ranges::contains(dispatching, 2));
#endif
// warn: use std::ranges::contains instead of std::ranges::find != end
static_assert(std::ranges::find(overlaid, 2) != overlaid.end());
// warn: use !std::ranges::contains instead of std::ranges::find == end
static_assert(std::ranges::find(dispatching, 2) == dispatching.end());

// count() reads each element, but contains() stops at the first match.
void registers(std::span<int volatile> status, std::array<int volatile, 2>& control, int volatile (&data)[2])
{
  (void)(std::ranges::count(status, 1) > 0);
  (void)(std::ranges::count(control, 1) == 0);
  (void)(std::ranges::count(data, 1) != 0);
}
void volatileValue(std::vector<int> const& values, int const volatile& status, int const& number)
{
  (void)(std::ranges::count(values, status) > 0);
  (void)(std::ranges::count(values, (status)) == 0);
  // warn: use std::ranges::contains instead of std::ranges::count > 0
  (void)(std::ranges::count(values, number) > 0);
  // Both read the value for each element up to the match.
  // warn: use std::ranges::contains instead of std::ranges::find != end
  (void)(std::ranges::find(values, status) != values.end());
}

constexpr bool findsInMutable()
{
  Mutable range;
  return std::ranges::find(range, 2) != std::cend(range);
}
static_assert(!findsInMutable());

// An advice for a template must hold for each of its instantiations.
template<class Range>
constexpr bool isMissing(Range const& range)
{
  return std::ranges::find(range, 2) == range.end();
}
template<class Range>
constexpr bool isAbsent(Range const& range)
{
  // warn: use !std::ranges::contains instead of std::ranges::find == end
  return std::ranges::find(range, 2) == range.end();
}
static_assert(isMissing(prefix) && !isMissing(preferred) && !isMissing(overlaid));
static_assert(!isAbsent(preferred) && !isAbsent(overlaid));

// One expansion uses the wrong end even without a fold expression.
template<class... Ranges>
constexpr auto matches(Ranges const&... ranges)
{
  return std::array{(std::ranges::find(ranges, 2) != ranges.end())...};
}
static_assert(matches(preferred, prefix) == std::array{true, false});

template<class... Ranges>
bool allContainTwo(Ranges const&... ranges)
{
  // warn: use std::ranges::contains instead of std::ranges::find != end
  return ((std::ranges::find(ranges, 2) != ranges.end()) && ...);
}
template bool allContainTwo(Values const&, Whole const&);

// warn: use std::ranges::contains instead of std::ranges::find != end
static_assert(std::ranges::find(preferred, 2) != preferred.end());
// warn: use std::ranges::contains instead of std::ranges::find != end
static_assert(std::ranges::find(preferred, 2) != std::cend(preferred));

template<class Range>
bool isUnused(Range& range)
{
  return std::ranges::count(range, 5) == 0;
}
bool counts(Values& values, std::istream& input)
{
  auto stream = std::views::istream<int>(input);
  return isUnused(values) && isUnused(stream);
}

// The search value is volatile in one instantiation only.
template<class Key>
bool hasKey(int const (&values)[2], Key const& key)
{
  return std::ranges::count(values, key) > 0;
}
bool readsKeyLessOften(int const (&values)[2], int const volatile& status, int const& number)
{
  return hasKey(values, status) || hasKey(values, number);
}
template<class Key>
bool hasPlainKey(int const (&values)[2], Key const& key)
{
  // warn: use std::ranges::contains instead of std::ranges::count > 0
  return std::ranges::count(values, key) > 0;
}
bool readsPlainKeys(int const (&values)[2], long const& other, int const& number)
{
  return hasPlainKey(values, other) || hasPlainKey(values, number);
}

// Another instantiation can call something else.
struct Finder
{
  template<class Range, class Value>
  auto operator()(Range const& range, Value const&) const
  {
    return range.begin();
  }
};
template<class Search>
bool searches(Values const& values, Search const& search)
{
  return search(values, 5) == values.end();
}
bool searchWithBoth(Values const& values)
{
  return searches(values, std::ranges::find) || searches(values, Finder{});
}
template<class Range>
bool isLambdaMissing(Range const& range)
{
  auto const test = [](auto const& values) { return std::ranges::count(values, 5) == 0; };
  return test(range);
}
bool countInLambda(Values const& values, std::span<int volatile> status)
{
  return isLambdaMissing(values) && isLambdaMissing(status);
}
// Code that an instantiation discards has no vote.
template<class Range>
bool isSearchable(Range const& range)
{
  if constexpr (requires { range.data(); })
  {
    // warn: use std::ranges::contains instead of std::ranges::find != end
    return std::ranges::find(range, 5) != range.end();
  }
  else
  {
    return false;
  }
}
bool searchOne(Values const& values)
{
  return isSearchable(values) || isSearchable(5);
}
