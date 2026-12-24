// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include <array>
#include <atomic>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

struct Item
{
  int id;
};

namespace net
{
  template <class T> struct Box
  {
    explicit Box(T) {}
  };
} // namespace net

template <class T> struct Box
{
  explicit Box(T) {}
  Box(T, T) {}
};

// IgnoredTemplates exempts only the named template, and only from removing arguments.
net::Box<Item> preserved{Item{}};
// warn: consider using CTAD
Box<Item> candidate{Item{}};
Box good{Item{}};
Box<int> explicitNumber{1};
// warn: CTAD deduces primitive template arguments
Box number{1};
// warn: CTAD deduces primitive template arguments
net::Box ignoredNumber{1};

struct SpecialItem : Item
{
};

void baseConversions(SpecialItem& special)
{
  Item& base = special;
  // warn: consider using CTAD
  Box<Item> exact{base};
  Box<Item> sliced{special};
  // warn: consider using CTAD
  auto explicitBase = Box<Item>{static_cast<Item>(special)};
  auto converted = Box<Item*>{&special};
  Item items[2]{};
  // warn: consider using CTAD
  auto decayed = Box<Item*>{items};
  static_assert(std::is_same_v<decltype(Box{special}), Box<SpecialItem>>);
  static_assert(std::is_same_v<decltype(Box{&special}), Box<SpecialItem*>>);
}

template <class T> void dependent(T value)
{
  auto boxed = Box{value};
}

#define INSPECT(expr) static_cast<void>(expr)
#define MAKE_BOX() Box{42}
#define FORWARD(expr) INSPECT(expr)

void primitives()
{
  using Count = std::size_t;
  // warn: CTAD deduces primitive template arguments
  auto count = std::atomic{Count{0}};
  auto explicitCount = std::atomic<Count>{0};
  // warn: CTAD deduces primitive template arguments
  auto parenthesized = Box(42);
  // warn: CTAD deduces primitive template arguments
  auto mixed = std::tuple{Item{}, 'a'};
  auto spelled = std::tuple<Item, char>{Item{}, 'a'};
  auto objects = std::tuple{Item{}, std::byte{1}};
  // warn: CTAD deduces primitive template arguments
  auto maybe = std::optional{1};
  // warn: CTAD deduces primitive template arguments
  auto list = std::vector{1, 2, 3};
  auto explicitList = std::vector<int>{1, 2, 3};

  // warn: use std::to_array<T>({...}) so the size stays deduced
  auto values = std::array{1, 2, 3};
  // warn: use std::to_array<T>({...}) so the size stays deduced
  std::array const moreValues{1.0F, 2.0F};
  auto explicitValues = std::to_array<int>({1, 2, 3});
  // warn: CTAD deduces primitive template arguments
  auto view = std::span{values};
  auto dynamic = std::span<int>{values.data(), values.size()};

  // warn: CTAD deduces primitive template arguments
  INSPECT(Box{42});
  static_cast<void>(MAKE_BOX());
  INSPECT(MAKE_BOX());
  FORWARD(MAKE_BOX());
  // warn: CTAD deduces primitive template arguments
  FORWARD(Box{43});
  dependent(42);
}

#undef FORWARD
#undef INSPECT
#undef MAKE_BOX

template <class T> struct Fallback
{
  Fallback(std::type_identity_t<T>) {}
  Fallback(T, std::type_identity_t<T>) {}
};

void pointerConversions(Item* item)
{
  // warn: consider using CTAD
  auto typed = std::atomic<Item*>{static_cast<Item*>(nullptr)};
  auto null = std::atomic<Item*>{nullptr};
  auto braced = std::atomic<Item*>{{nullptr}};
  std::atomic<Item*> zero{0};
  // warn: consider using CTAD
  auto member = Box<int Item::*>{&Item::id};
  auto nullMember = Box<int Item::*>{nullptr};

  // A braced fallback doesn't participate in deduction; a bare nullptr conflicts with T.
  // warn: consider using CTAD
  auto contextual = Box<Item*>{item, {nullptr}};
  auto conflict = Box<Item*>{item, nullptr};
  // warn: consider using CTAD
  auto converted = Fallback<Item*>{item, nullptr};
  auto noDeduction = Fallback<Item*>{item};

  // warn: consider using CTAD
  auto pair = std::pair<Item*, Item*>{item, item};
  auto missingSecond = std::pair<Item*, Item*>{item, {nullptr}};
  // warn: consider using CTAD
  auto mixed = std::tuple<Item*, std::nullptr_t>{item, nullptr};
  auto changed = std::tuple<Item*, Item*>{item, nullptr};
  // The copy and pair deduction guides would unwrap the single element.
  auto nested = std::tuple<std::tuple<Item*, std::nullptr_t>>{mixed};
  auto unpacked = std::tuple<std::pair<Item*, Item*>>{pair};
}

template <class T> struct Bag
{
  Bag(std::initializer_list<T>) {}
  Bag(T const*, T const*) {}
};

void initializerLists(Item* item)
{
  // warn: consider using CTAD
  auto typed = Bag<Item*>{item, static_cast<Item*>(nullptr)};
  auto conflict = Bag<Item*>{item, nullptr};
  auto nestedNull = Bag<Item*>{{nullptr}};
  auto contextual = Box<std::initializer_list<Item*>>{{item}};
  // Without <Item>, the initializer-list constructor wins and deduces Bag<Item*>.
  auto range = Bag<Item>{item, item + 1};

  // warn: consider using CTAD
  auto rows = std::vector<Item>{Item{1}, Item{2}};
  auto contextualRows = std::vector<Item>{{1}, {2}};
  auto filled = std::vector<Item>(10, Item{});
  auto copy = std::vector<Item>{rows};
}

struct Alternate
{
};

template <class Encoding = Item> struct Input
{
  template <class View> explicit Input(View const&) {}
};

template <class View> Input(View const&) -> Input<Item>;

template <class T = Item const> struct Qualified
{
  Qualified(Item) {}
};

template <class T, int N = 10> struct Buffer
{
  Buffer(T) {}
};

template <class... Ts> struct Packed
{
  template <class... Us> Packed(Us&&...) {}
};

int key;
template <int* Key> struct Keyed
{
  Keyed(Item) {}
};

void nonDeducedArguments(Item* item)
{
  // warn: consider using CTAD
  auto sameGuide = Input<Item>{item};
  auto differentGuide = Input<Alternate>{item};
  auto differentCv = Qualified<Item>{Item{}};
  auto differentSize = Buffer<Item, 5>{Item{}};
  auto unrelatedPack = Packed<Item*, Item*>{item, nullptr};
  auto address = Keyed<&key>{Item{}};
}
