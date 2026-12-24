// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include <algorithm>
#include <functional>
#include <iterator>
#include <vector>

struct Item
{
  int id;
  int rank;
  bool flag : 1;
  bool valid() const { return id > 0; }
  bool matches() const;
  bool matches(int) const;
  bool ready(int limit = 0) const;
};

#define VALID [](Item const& item) { return item.valid(); }

void test(std::vector<Item>& v)
{
  std::vector<int> ids;
  // warn: use a projection instead of a single-argument lambda
  (void)std::ranges::any_of(v, [](Item const& item) { return item.valid(); });
  // warn: use a projection instead of a single-argument lambda
  std::ranges::transform(v, std::back_inserter(ids), [](Item const& item) { return item.id; });
  // warn: use std::ranges::less with a projection instead of a double-argument lambda
  std::ranges::sort(v, [](Item const& a, Item const& b) { return a.id < b.id; });

  (void)std::ranges::any_of(v,
                            [](Item const& item)
                            {
                              if (item.id == 0)
                                return false;
                              return item.valid();
                            });
  (void)std::ranges::any_of(v, [](Item const& item) { return item.valid() && item.id > 10; });
  (void)std::ranges::any_of(v, [](auto const& item) { return item.valid(); });
  (void)std::ranges::any_of(v, VALID);
  (void)std::ranges::any_of(v, [](Item const& item) { return item.flag; });
  (void)std::ranges::any_of(v, [](Item const& item) { return item.matches(); });
  (void)std::ranges::any_of(v, [](Item const& item) { return item.ready(); });
  (void)std::ranges::any_of(v, [](Item const& item) { return item.valid(); }, std::identity{});
  std::ranges::sort(v, [](Item const& a, Item const& b) { return a.id < b.id; }, std::identity{});
  std::ranges::sort(v, [](Item const& a, Item const& b) { return a.id < b.rank; });
  std::ranges::sort(v, [](Item const& a, Item const& b) { return b.id < a.id; });
  std::sort(v.begin(), v.end(), [](Item const& a, Item const& b) { return a.id < b.id; });
  auto callback = [](Item const& item) { return item.id; };
}
