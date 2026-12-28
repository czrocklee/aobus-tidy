// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include <algorithm>
#include <chrono>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

struct Item
{
  int id;
  int rank;
  bool flag : 1;
  bool active;
  bool valid() const { return id > 0; }
  bool matches() const;
  bool matches(int) const;
  bool ready(int limit = 0) const;
};

struct Base
{
  bool check() const;
  virtual constexpr bool enabled() const { return false; }
};

struct Derived : Base
{
  using Base::check;
  bool check(int) const;
  template<class T = int>
  bool test() const;
  constexpr bool enabled() const override { return true; }
};

using Rows = Derived[1];
constexpr Rows rows{};
static_assert(!std::ranges::any_of(rows, [](Derived const& item) { return item.Base::enabled(); }));
static_assert(std::ranges::any_of(rows, &Base::enabled));
// warn: use a member pointer as the predicate instead of a lambda
static_assert(std::ranges::any_of(rows, [](Derived const& item) { return item.enabled(); }));

void overloaded(Derived (&items)[2])
{
  (void)std::ranges::any_of(items, [](Derived const& item) { return item.check(); });
  (void)std::ranges::any_of(items, [](Derived const& item) { return item.test(); });
}

struct Source
{
  operator Item() const;
};
static_assert(!std::is_invocable_v<decltype(&Item::id), Source&>);

struct Ranked : Item
{
  Ranked(Item const&);
};

struct Sources
{
  using value_type = Item;
  Source* begin();
  Source* end();
};

void converted(std::vector<Source>& input, Item (&items)[2], Sources sources, std::map<int, Item> const& entries)
{
  std::vector<int> ids;
  // warn: use a member pointer as the predicate instead of a lambda
  (void)std::ranges::any_of(entries, [](std::map<int, Item>::value_type const& entry) { return entry.first; });
  (void)std::ranges::any_of(sources, [](Item const& item) { return item.valid(); });
  (void)std::ranges::any_of(input, [](Item const& item) { return item.valid(); });
  std::ranges::transform(input, std::back_inserter(ids), [](Item const& item) { return item.id; });
  std::ranges::sort(input, [](Item const& a, Item const& b) { return a.id < b.id; });
  // warn: use a member pointer as the predicate instead of a lambda
  (void)std::ranges::any_of(items, [](Item const& item) { return item.valid(); });
  std::ranges::sort(items, [](Item const& a, Ranked const& b) { return a.id < b.id; });
  // warn: use std::ranges::less with a projection instead of a double-argument lambda
  std::ranges::sort(items, [](Item const& a, Item const& b) { return a.id < b.id; });
}

void libraryMethods(std::vector<std::string>& names, std::vector<std::chrono::seconds>& times)
{
  (void)std::ranges::any_of(names, [](std::string const& name) { return name.empty(); });
  (void)std::ranges::any_of(times, [](std::chrono::seconds const& time) { return time.count(); });
}

#define VALID [](Item const& item) { return item.valid(); }

void test(std::vector<Item>& v)
{
  std::vector<int> ids;
  // warn: use a member pointer as the predicate instead of a lambda
  (void)std::ranges::any_of(v, [](Item const& item) { return item.valid(); });
  // warn at []: use a member pointer as the predicate instead of a lambda$
  (void)std::ranges::all_of(v, [](Item const& item) { return item.valid(); });
  // warn: use a member pointer as the predicate instead of a lambda
  (void)std::ranges::count_if(v, [](Item const& item) { return item.active; });
  // warn at []: use a member pointer as the transform operation instead of a lambda$
  std::ranges::transform(v, std::back_inserter(ids), [](Item const& item) { return item.id; });
  // warn: use std::ranges::less with a projection instead of a double-argument lambda
  std::ranges::sort(v, [](Item const& a, Item const& b) { return a.id < b.id; });

  (void)std::ranges::all_of(v, &Item::valid);
  (void)std::ranges::count_if(v, &Item::active);
  std::ranges::transform(v, std::back_inserter(ids), &Item::id);
  std::ranges::sort(v, std::ranges::less{}, &Item::id);

  (void)std::ranges::any_of(v,
                            [](Item const& item)
                            {
                              if (item.id == 0) return false;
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

class Account : private Item
{
public:
  Account();
  static bool any(Account const (&accounts)[2])
  {
    // std::ranges cannot use the private base.
    return std::ranges::any_of(accounts, [](Account const& account) { return account.id; }) ||
           std::ranges::any_of(accounts, [](Account const& account) { return account.valid(); }) ||
           // warn: use a member pointer as the predicate instead of a lambda
           std::ranges::any_of(accounts, [](Account const& account) { return account.open; });
  }

private:
  bool open;
};
static_assert(!std::is_invocable_v<decltype(&Item::id), Account&>);

struct Left : Item
{};
struct Right : Item
{};
struct Both
  : Left
  , Right
{};
struct Counted : Left
{};
static_assert(!std::is_invocable_v<decltype(&Left::id), Both&>);
static_assert(std::is_invocable_v<decltype(&Left::id), Counted&>);

void inherited(Both (&both)[2], Counted (&counted)[2])
{
  (void)std::ranges::any_of(both, [](Both const& both) { return both.Left::id; });
  std::ranges::sort(both, [](Both const& a, Both const& b) { return a.Left::id < b.Right::id; });
  // warn: use a member pointer as the predicate instead of a lambda
  (void)std::ranges::any_of(counted, [](Counted const& item) { return item.Left::id; });
  // warn: use std::ranges::less with a projection instead of a double-argument lambda
  std::ranges::sort(counted, [](Counted const& a, Counted const& b) { return a.id < b.id; });
}

// Invoking a member pointer would bind a reference to a misaligned field.
struct [[gnu::packed]] Packet
{
  char tag;
  int size;
};
struct Mixed
{
  char tag;
  [[gnu::packed]] int size;
  int count;
};
#pragma pack(push, 1)
struct Frame
{
  char tag;
  int size;
};
#pragma pack(pop)
#pragma pack(push, 8)
struct Header
{
  typedef int UnalignedInt [[gnu::aligned(1)]];
  char tag;
  UnalignedInt offset;
  int size;
};
#pragma pack(pop)

void packed(Packet (&packets)[2], Mixed (&mixed)[2], Frame (&frames)[2], Header (&headers)[2])
{
  (void)std::ranges::any_of(packets, [](Packet const& packet) { return packet.size; });
  (void)std::ranges::any_of(mixed, [](Mixed const& item) { return item.size; });
  (void)std::ranges::any_of(frames, [](Frame const& frame) { return frame.size; });
  std::ranges::sort(frames, [](Frame const& a, Frame const& b) { return a.size < b.size; });
  // warn: use a member pointer as the predicate instead of a lambda
  (void)std::ranges::any_of(mixed, [](Mixed const& item) { return item.count; });
  (void)std::ranges::any_of(headers, [](Header const& header) { return header.offset; });
  // warn: use a member pointer as the predicate instead of a lambda
  (void)std::ranges::any_of(headers, [](Header const& header) { return header.size; });
}

#pragma pack(push, 1)
// Packing this unrelated base alone does not affect Natural::size.
struct Prefix
{
  char lead;
};
struct Compact : Header
{
  char tail;
};
// Aligning the whole object does not realign the Header base after Prefix.
struct alignas(int) Shifted
  : Prefix
  , Header
{};
#pragma pack(pop)
struct Layered : Shifted
{};
struct Natural
  : Prefix
  , Header
{};

void packedBases(Compact (&compact)[2], Shifted (&shifted)[2], Layered (&layered)[2], Natural (&natural)[2])
{
  (void)std::ranges::any_of(compact, [](Compact const& row) { return row.size; });
  (void)std::ranges::any_of(shifted, [](Shifted const& row) { return row.size; });
  (void)std::ranges::any_of(layered, [](Layered const& row) { return row.size; });
  // warn: use a member pointer as the predicate instead of a lambda
  (void)std::ranges::any_of(natural, [](Natural const& row) { return row.size; });
}

#if __cplusplus >= 202302L
struct Literal
{
  int value;
  consteval bool set() const { return value != 0; }
};
constexpr Literal literals[]{{0}, {1}};
// The address of an immediate function cannot reach the algorithm at run time.
consteval bool anySet()
{
  return std::ranges::any_of(literals, [](Literal const& literal) { return literal.set(); });
}
static_assert(anySet());
#endif

#define CHECK(condition) static_cast<void>((condition) ? 0 : 1)
void macros(std::vector<Item>& v)
{
  // warn: use a member pointer as the predicate instead of a lambda
  CHECK(std::ranges::any_of(v, [](Item const& item) { return item.valid(); }));
}

// A member pointer passes a reference to the member, but the lambda returns a copy.
struct Sink
{
  bool copied = false;
  Sink() = default;
  Sink(int);
  constexpr void operator=(int&&) { copied = true; }
  constexpr void operator=(int const&) { copied = false; }
};
struct Row
{
  int value;
  int const& reference() const { return value; }
  int computed() const { return value; }
};
constexpr bool receivesCopy()
{
  struct Cell
  {
    int value;
  };
  Cell const cells[]{{7}};
  Sink sinks[1];
  std::ranges::transform(cells, sinks, [](Cell const& cell) { return cell.value; });
  return sinks[0].copied;
}
static_assert(receivesCopy());
void outputs(std::vector<Row> const& rows, Sink* sinks, int* numbers, std::vector<long>& totals, std::vector<Sink>& all)
{
  std::ranges::transform(rows, sinks, [](Row const& row) { return row.reference(); });
  std::ranges::transform(rows, all.begin(), [](Row const& row) { return row.value; });
  std::ranges::transform(rows, std::back_inserter(all), [](Row const& row) { return row.value; });
  // warn: use a member pointer as the transform operation instead of a lambda
  std::ranges::transform(rows, sinks, [](Row const& row) { return row.computed(); });
  // warn: use a member pointer as the transform operation instead of a lambda
  std::ranges::transform(rows, numbers, [](Row const& row) { return row.value; });
  // warn: use a member pointer as the transform operation instead of a lambda
  std::ranges::transform(rows, numbers, [](Row const& row) { return row.reference(); });
  // warn: use a member pointer as the transform operation instead of a lambda
  std::ranges::transform(rows, std::back_inserter(totals), [](Row const& row) { return row.value; });
  std::ranges::transform(rows, sinks, &Row::computed);
}

// The constness of the iterator selects the operator that the algorithm calls.
struct Selecting
{
  using difference_type = std::ptrdiff_t;
  int& operator*() const;
  Sink& operator*();
  Selecting& operator++();
  Selecting operator++(int);
};
struct Consistent
{
  using difference_type = std::ptrdiff_t;
  long& operator*() const;
  int& operator*();
  Consistent& operator++();
  Consistent operator++(int);
};
void overloadedOutputs(std::vector<Row> const& rows)
{
  std::ranges::transform(rows, Selecting{}, [](Row const& row) { return row.value; });
  // warn: use a member pointer as the transform operation instead of a lambda
  std::ranges::transform(rows, Consistent{}, [](Row const& row) { return row.value; });
}

struct Probe
{
  bool flag;
  bool checked() const noexcept { return flag; }
  bool mayThrow() const;
};

void effects(Probe (&input)[1])
{
  (void)std::ranges::all_of(input, [](Probe const volatile& row) { return row.flag; });
  std::ranges::sort(input, [](Probe const volatile& a, Probe const& b) { return a.flag < b.flag; });
  (void)std::ranges::all_of(input, [](Probe const& row) noexcept { return row.mayThrow(); });
  // warn: use a member pointer as the predicate
  (void)std::ranges::all_of(input, [](Probe const& row) noexcept { return row.checked(); });
  // warn: use a member pointer as the predicate
  (void)std::ranges::all_of(input, [](Probe const& row) { return row.mayThrow(); });
}

struct Answer
{
  constexpr operator bool() && { return true; }
  constexpr operator bool() const && { return false; }
};
struct SourceRow
{
  constexpr Answer const probe() const { return {}; }
  constexpr Answer normal() const { return {}; }
};
constexpr SourceRow sources[1]{};
static_assert(std::ranges::all_of(sources, [](SourceRow const& row) { return row.probe(); }));
static_assert(!std::ranges::all_of(sources, &SourceRow::probe));
// warn: use a member pointer as the predicate
static_assert(std::ranges::all_of(sources, [](SourceRow const& row) { return row.normal(); }));

struct AnswerSink
{
  bool fromConst = false;
  constexpr void operator=(Answer const&) { fromConst = true; }
  constexpr void operator=(Answer&&) { fromConst = false; }
};
constexpr bool changesResult()
{
  AnswerSink first[1]{}, second[1]{};
  std::ranges::transform(sources, first, [](SourceRow const& row) { return row.probe(); });
  std::ranges::transform(sources, second, &SourceRow::probe);
  return !first[0].fromConst && second[0].fromConst;
}
static_assert(changesResult());

struct Parent
{
protected:
  bool active = false;
  constexpr bool test() const { return false; }
  bool visible = true;
};
struct Child : Parent
{
  bool active = true;
  constexpr bool test() const { return true; }
  static constexpr bool check()
  {
    Child children[1]{};
    bool a = std::ranges::all_of(children, [](Child const& row) { return row.Parent::active; });
    bool b = std::ranges::all_of(children, [](Child const& row) { return row.Parent::test(); });
    std::ranges::sort(children, [](Child const& a, Child const& b) { return a.Parent::active < b.Parent::active; });
    // warn: use a member pointer as the predicate
    bool c = std::ranges::all_of(children, [](Child const& row) { return row.visible; });
    return !a && !b && c && std::ranges::all_of(children, &Child::active) && std::ranges::all_of(children, &Child::test);
  }
};
static_assert(Child::check());

struct Indirect
{
  Sink* position;
  using difference_type = std::ptrdiff_t;
  int& operator*() const;
  friend constexpr Sink& operator*(Indirect& it) { return *it.position; }
  friend constexpr Sink& operator*(Indirect&& it) { return *it.position; }
  constexpr Indirect& operator++() { ++position; return *this; }
  constexpr Indirect operator++(int) { auto old = *this; ++*this; return old; }
};
static_assert(std::is_same_v<std::iter_reference_t<Indirect>, Sink&>);
constexpr bool changesAssignment()
{
  Row rows[1]{{7}};
  Sink first[1]{}, second[1]{};
  std::ranges::transform(rows, Indirect{first}, [](Row const& row) { return row.value; });
  std::ranges::transform(rows, Indirect{second}, &Row::value);
  return first[0].copied && !second[0].copied;
}
static_assert(changesAssignment());

template<class T> struct CountingAllocator : std::allocator<T>
{
  static inline int copies = 0;
  void construct(T* dest, T const& src) { ++copies; std::construct_at(dest, src); }
  void construct(T* dest, T&& src) { std::construct_at(dest, std::move(src)); }
};
void customOutput(Row (&rows)[1], std::vector<int, CountingAllocator<int>>& output)
{
  std::ranges::transform(rows, std::back_inserter(output), [](Row const& row) { return row.value; });
  // warn: use a member pointer as the transform operation
  std::ranges::transform(rows, std::back_inserter(output), [](Row const& row) { return row.computed(); });
}

// std::ranges::less needs all comparisons.
enum Ordered
{
  low,
  high,
};
enum Unordered
{
  first,
  second,
};
bool operator==(Unordered, Unordered) = delete;
struct Task
{
  Ordered priority;
  Unordered phase;
};
void enumerations(Task (&tasks)[2])
{
  // warn: use std::ranges::less with a projection instead of a double-argument lambda
  std::ranges::sort(tasks, [](Task const& a, Task const& b) { return a.priority < b.priority; });
  std::ranges::sort(tasks, [](Task const& a, Task const& b) { return a.phase < b.phase; });
}
