// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include <algorithm>
#include <functional>
#include <istream>
#include <iterator>
#include <ranges>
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
  // warn: use std::ranges::contains instead of std::ranges::find != end
  (void)(std::ranges::find(v, 5) != v.end());
  // warn: use !std::ranges::contains instead of std::ranges::find == end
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
  (void)(std::ranges::find(v, 5, std::identity{}) != v.end());
  (void)(std::ranges::count(v, 5, std::identity{}) > 0);
  (void)(std::ranges::count(v.begin(), v.end(), 5) > 0);
}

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

template <class T> bool exists(std::vector<T> const& v, T x)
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
