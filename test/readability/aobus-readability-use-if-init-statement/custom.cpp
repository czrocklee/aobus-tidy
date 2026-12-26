// SPDX-License-Identifier: MIT

// option: MaxDeclarationLength=38
// option: RaiiTypes=pool::Slot;net::Connection
// option: RaiiSuffixes=Lease;Permit

#define NDEBUG
#include <array>
#include <cassert>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>

namespace pool
{
  struct Slot
  {
    bool ready;
  };
} // namespace pool

struct Slot
{
  bool ready;
};
struct ReadPermit
{
};

void inspect(int input, int* ptr)
{
  // warn: variable 'count' is only used inside the following 'if' statement
  auto count = input;
  if (count > 0)
  {
  }
  // warn: variable 'key' is only used inside the following 'switch' statement
  int key = input + 1;
  switch (key)
  {
  default:
    break;
  }
  // Condition declarations are already scoped to the if.
  if (bool ready = input > 0)
  {
  }
  if (auto* p = ptr)
  {
  }
  if (auto opt = std::optional{input})
  {
  }

  int initial = input;
  if (int n = initial)
  {
  }
  int* savedPtr = ptr;
  if (auto* p = savedPtr; p != nullptr)
  {
  }

  int deliberatelyLongVariableName = input;
  if (deliberatelyLongVariableName > 0)
    return;

  int reused = input;
  if (reused > 0)
  {
  }
  (void)reused;

  static int saved = input;
  if (saved > 0)
    return;

  int first = input, last = input + 1;
  if (first < last)
    return;

  constexpr int limit = 1;
  if (input > limit)
  {
  }
}

constexpr int evaluate(int input)
{
  int x = input;
  if consteval { return x + 1; }
  int y = input;
  if !consteval { return y - 1; }
  return 0;
}

int ordinary(int input)
{
  // warn: variable 'z' is only used inside the following 'if' statement
  int z = input;
  if constexpr (true) return z;
}

struct Pair { int a, b; };
int bindings(Pair pair)
{
  // warn: variable [...] is only used inside the following 'if' statement
  auto [x, y] = pair;
  if (x > 0) return y;
  auto [first, last] = pair;
  if (first > 0) return 1;
  return last;
}

int shadowed(Pair pair)
{
  auto [x, y] = pair;
  if (x) { int y = 2; return y; }
  return 0;
}

int nested(Pair pair)
{
  // warn: variable [...] is only used inside the following 'if' statement
  auto [x, y] = pair;
  if (x) { if (x > 1) { int y = 1; return y; } return y; }
  return 0;
}

int separate(int input)
{
  // warn: variable 'value' is only used inside the following 'if' statement
  int value = input;
  if (value) return 1;
  auto identity = [](int value) { return value; };
  return identity(0);
}

struct Self { int number; int const* ptr = &number; };
constexpr int borrowedBinding(int n)
{
  int const* saved = nullptr;
  auto [value, ptr] = Self{n};
  if (value > 0) saved = ptr;
  return saved ? *saved : 0;
}
static_assert(borrowedBinding(3) == 3);

struct Observed
{
  int value = 3;
  constexpr Observed(int*& saved) { saved = &value; }
};
constexpr int registered()
{
  int* saved = nullptr;
  auto [x] = Observed{saved};
  if (x == 0) return 0;
  return *saved;
}
static_assert(registered() == 3);

struct Item
{
  int value;
  Item() = default;
  constexpr Item(int n, int*& saved) : value(n) { saved = &value; }
};
constexpr int arrayElement()
{
  int* p = nullptr;
  using Items = std::array<Item, 1>;
  static_assert(std::is_trivial_v<Items>);
  auto [item] = Items{Item{3, p}};
  if (!item.value) return 0;
  return *p;
}
static_assert(arrayElement() == 3);

struct Group { Item item; };
static_assert(std::is_aggregate_v<Group> && std::is_trivial_v<Group>);
constexpr int registeredMember()
{
  int* ptr = nullptr;
  Group group{{3, ptr}};
  if (!group.item.value) return 0;
  return *ptr;
}
static_assert(registeredMember() == 3);

constexpr int optionalElement()
{
  int* p = nullptr;
  using Maybe = std::optional<Observed>;
  Maybe item{std::in_place, p};
  if (!item.has_value()) return 0;
  return *p;
}
static_assert(optionalElement() == 3);

constexpr int selfReference(int n)
{
  int* saved = nullptr;
  int value = (saved = &value, n);
  if (value == 0) return 0;
  return *saved;
}
static_assert(selfReference(7) == 7);

void capturedBinding(Pair pair)
{
  auto [key, value] = pair;
  if (key) return;
  auto read = [value] { return value; };
}

constexpr int borrowed(int input)
{
  int* ptr = nullptr;
  int local = input;
  if (input > 0)
    ptr = &local;
  return ptr ? *ptr : 0;
}
static_assert(borrowed(1) == 1);

constexpr bool remember(int const& value, int const*& saved)
{
  saved = &value;
  return true;
}

constexpr int borrowedInCondition(int input)
{
  int const* ptr = nullptr;
  int local = input;
  if (remember(local, ptr))
  {
  }
  return *ptr;
}
static_assert(borrowedInCondition(3) == 3);

struct Nested { Pair pair; };
constexpr int borrowedMember()
{
  int const* ptr = nullptr;
  Nested local{{1, 2}};
  if (remember(local.pair.b, ptr))
  {
  }
  return *ptr;
}
static_assert(borrowedMember() == 2);

struct Flag
{
  int value;
  static inline int const* saved;
  operator bool() const { saved = &value; return true; }
};
struct State { Flag flag; };
int converted(Flag input)
{
  // warn: variable 'flag' is only used inside the following 'if' statement
  Flag flag = input;
  if (!flag.value) return 0;
  State state{input};
  if (state.flag)
  {
  }
  return *Flag::saved;
}

struct Mixed { Pair first; volatile int second; };
struct QualifiedPair { Pair first; volatile Pair second; };
static_assert(std::is_trivial_v<Mixed>);
void qualified()
{
  Mixed mixed{};
  if (mixed.first.a) return;
  QualifiedPair both{};
  if (both.first.a) return;
  volatile Nested observed{};
  if (observed.pair.a) return;
  // warn: variable 'plain' is only used inside the following 'if' statement
  Nested plain{};
  if (plain.pair.a) return;
  return;
}

struct Observer
{
  Observer const*& saved;
  bool remember() const
  {
    saved = this;
    return true;
  }
};

bool remembered()
{
  Observer const* saved = nullptr;
  Observer local{saved};
  if (local.remember())
  {
  }
  return saved->saved != nullptr;
}

template <class T> bool positive(T input)
{
  T copy = input;
  if (copy > 0)
    return true;
  return false;
}
template bool positive(int);

struct Timer
{
  ~Timer();
  bool expired() const;
};

void save(int const&);
void consume(std::string_view);
void lifetimes(bool ready, std::string text)
{
  std::string_view view;
  std::string buffer = text;
  if (!buffer.empty())
    view = buffer;
  consume(view);

  int value = 1;
  if (ready)
    save(value);

  std::function<int()> read;
  int captured = 2;
  if (ready)
    read = [&] { return captured; };
  if (read)
    save(read());

  Timer timer{};
  if (timer.expired())
    return;

  bool const* saved = nullptr;
  Slot slot{};
  if (slot.ready)
    saved = &slot.ready;
  if (saved && *saved)
    return;

  int output = 0;
  // warn: variable 'copy' is only used inside the following 'if' statement
  int copy = 1;
  if (ready)
    output = copy;
  save(output);
}

void packedResource()
{
  std::tuple<int, ReadPermit> group{};
  if (std::get<0>(group))
    return;
}

void resources()
{
  using Entry = pool::Slot;
  Entry slot{};
  if (slot.ready)
  {
  }
  // warn: variable 'other' is only used inside the following 'if' statement
  Slot other{};
  if (other.ready)
  {
  }
  std::optional<ReadPermit> permit;
  if (permit.has_value())
  {
  }
  std::optional<int> number;
  if (number.has_value())
  {
  }
  std::unique_ptr<int> owner;
  if (owner != nullptr)
  {
  }
}

// The statement is not visible, or is not the only one in another configuration.
int load(int);
void log(int);
void stop();
#define CHECK_OK(rc) if ((rc) != 0) stop()
#ifdef DEBUG
#define TRACE(value) log(value)
#else
#define TRACE(value)
#endif
#define DEBUG_LOG TRACE
#define TWICE(value) ((value) + (value))
void configurations(int input)
{
  int rc = load(input);
  CHECK_OK(rc);

#ifdef DEBUG
  int first = load(1);
#else
  int first = load(2);
#endif
  if (first > 0)
    log(first);

  int second = load(2);
#ifndef DEBUG
  if (second > 0)
    log(second);
#endif

  int third = load(3);
  if (third < 0)
    return;
#ifdef DEBUG
  log(third);
#endif

  int fourth = load(4);
  if (fourth < 0)
    return;
  assert(fourth < 10);

  int fifth = load(5);
  if (fifth < 0)
    return;
  TRACE(TWICE(input) + fifth);

  int traced = load(input);
  if (traced < 0)
    return;
  DEBUG_LOG(traced);

  auto [sixth, seventh] = Pair{1, 2};
  if (sixth < 0)
    return;
#if 0
  log(seventh);
#endif

  // Code that is skipped inside the statement keeps the name in scope.
  // warn: variable 'eighth' is only used inside the following 'if' statement
  int eighth = load(8);
  if (eighth < 0)
  {
#ifdef DEBUG
    log(eighth);
#endif
    assert(eighth > -10);
    DEBUG_LOG(eighth);
  }

  // Neither a comment, a string nor another block uses the variable.
  // warn: variable 'ninth' is only used inside the following 'if' statement
  int ninth = load(9);
  if (ninth < 0)
    return;
#ifdef DEBUG
  puts("ninth"); // ninth
  log(input);
#endif
  log(TWICE(input));
}

void assumptions(int input)
{
  int n = load(input);
  if (n <= 0) return;
  [[assume(n > 0)]];

  // warn: variable 'm' is only used inside the following 'if' statement
  int m = load(input);
  if (m > 0) log(m);
  [[assume(input > 1)]];
}

void otherBlock(int ninth)
{
#ifdef DEBUG
  log(ninth);
#endif
  assert(ninth < 10);
}

int jumps(int count)
{
  // An init-statement would be skipped by the jump.
  int value = load(count);
  if (value > 0)
  {
  again:
    log(count);
  }
  if (--count > 0)
    goto again;

  // warn: variable 'inner' is only used inside the following 'if' statement
  int inner = load(count);
  if (inner > 0)
  {
  repeat:
    if (++count < 3)
      goto repeat;
    goto done;
  }
done:
  return count;
}

int computed(int count)
{
  void* target = &&again;
  int value = load(count);
  if (value > 0)
  {
  again:
    target = nullptr;
  }
  if (--count > 0)
    goto *target;
  return count;
}

// get() can keep the address of the object behind a structured binding.
struct Token
{
  int value;
};
template <> struct std::tuple_size<Token> : std::integral_constant<std::size_t, 1>
{
};
template <> struct std::tuple_element<0, Token>
{
  using type = int;
};
int* saved;
template <std::size_t I> int& get(Token&& token)
{
  saved = &token.value;
  return *saved;
}
int savedAddress(int count)
{
  auto [value] = Token{count};
  if (value == 0)
    return 0;
  return *saved;
}

// The attribute runs a function when the variable goes out of scope.
int released;
void release(int* value)
{
  released += *value;
}
int cleanup(int count)
{
  [[gnu::cleanup(release)]] int early = load(count);
  if (early < 0)
    return 2;
  // warn: variable 'plain' is only used inside the following 'if' statement
  int plain = load(count);
  if (plain < 0)
    return 2;
  return released;
}
void cleanupAtTheEnd(int count)
{
  [[gnu::cleanup(release)]] int last = load(count);
  if (last < 0)
  {
    released = 0;
  }
}

#if __cplusplus >= 202002L
// using enum redeclares each enumerator in the branch.
enum class Color
{
  Red,
  Green
};
Color load();
struct Channel
{
  int level;
};
int enumerators(int count)
{
  int Red = load(count);
  if (Red > 0)
  {
    using enum Color;
    return static_cast<int>(load() == Green);
  }
  auto [Green] = Channel{count};
  if (Green > 0)
  {
    using enum Color;
    return static_cast<int>(load());
  }
  // warn: variable 'Blue' is only used inside the following 'if' statement
  int Blue = load(count);
  if (Blue > 0)
  {
    using enum Color;
    return static_cast<int>(load() == Red);
  }
  return 0;
}
#endif
