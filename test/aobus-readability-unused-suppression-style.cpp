// SPDX-License-Identifier: MIT

#include <tuple>
#include <type_traits>

int read();
void flush();
void ignore(int value, [[maybe_unused]] int other)
{
  // warn: void cast '(void)expr' suppresses unused warnings; use [[maybe_unused]]
  (void)value;
  (void)other;
  std::ignore = other;
  // warn: 'std::ignore = value' suppresses unused warnings; use [[maybe_unused]]
  std::ignore = value;
  std::ignore = read();

  // warn: discards a value; use 'std::ignore = ...' instead
  static_cast<void>(read());
  static_cast<void>(flush());
  (void)flush();
  (void)0;
  static_cast<void>(0);
}

template <class T>
auto probe(T const& value) -> decltype(static_cast<void>(value.read()));

void expressions(bool enabled)
{
  using Result = decltype(static_cast<void>(read()));
  static_assert(std::is_void_v<Result>);
  enabled ? (void)read() : flush();
  ((void)read(), flush());
  (void)read(), (void)read();
  using Assigned = decltype(std::ignore = enabled);
  static_assert(!std::is_void_v<Assigned>);
  return static_cast<void>(read());
}

void bindings()
{
  auto [left, right] = std::tuple{1, 2};
  // warn: void cast '(void)expr' suppresses unused warnings; use [[maybe_unused]]
  (void)left;
  // warn: void cast 'static_cast<void>(expr)' suppresses unused warnings; use [[maybe_unused]]
  static_cast<void>(right);
  // warn: 'std::ignore = left' suppresses unused warnings; use [[maybe_unused]]
  std::ignore = left;
  [[maybe_unused]] auto [first, second] = std::tuple{1, 2};
  (void)first;
  std::ignore = second;
}

void standalone(bool enabled)
{
  if (enabled)
    // warn: discards a value; use 'std::ignore = ...' instead
    (void)read();
  // warn: discards a value; use 'std::ignore = ...' instead
  ((void)read());
  if (enabled)
    // warn: discards a value; use 'std::ignore = ...' instead
    [[likely]] (void)read();
}

template<class F> void run(F f)
{
  (void)f();
  // warn: discards a value; use 'std::ignore = ...' instead
  (void)read();
}

void observe(volatile int& reg)
{
  (void)reg;
  static_cast<void>(reg);
  run(read);
  run(flush);
}

template<class... Args>
void discard(Args&&... args)
{
  ((void)args, ...);
  (static_cast<void>(args), ...);
}

template void discard<int, long>(int&&, long&&);

struct Registrar
{
  Registrar();
};
thread_local Registrar registrar;
extern int counter;
struct Module
{
  static thread_local Registrar instance;
  static int count;
};

// Naming these variables can initialize them, and an attribute on the declaration would not.
void touch()
{
  (void)registrar;
  static_cast<void>(Module::instance);
  (void)Module::count;
  std::ignore = counter;

  static int calls = read();
  // warn: void cast '(void)expr' suppresses unused warnings; use [[maybe_unused]]
  (void)calls;
  [] { (void)calls; }();
}

struct Session
{
  int id;
};

auto capture(Session session, int value)
{
  // The use keeps the session alive in the closure. An init-capture takes no attribute.
  auto copy = [session] { (void)session; };
  auto implicit = [=] { static_cast<void>(session); };
  auto reference = [&] { std::ignore = value; };
  auto initialized = [owner = session, count = 1]
  {
    (void)owner;
    std::ignore = count;
  };
  auto parameter = [](int unused)
  {
    // warn: void cast '(void)expr' suppresses unused warnings; use [[maybe_unused]]
    (void)unused;
    int local = 0;
    // warn: 'std::ignore = local' suppresses unused warnings; use [[maybe_unused]]
    std::ignore = local;
  };
  return std::tuple{copy, implicit, initialized, parameter, (reference(), 0)};
}

void functional()
{
  // warn: void cast 'void(expr)' discards a value; use 'std::ignore = ...' instead
  void(read() + 1);
  return void(read());
}

// std::ignore binds a reference. This reads a bit-field, and requires the definition of a static data member.
struct Flags
{
  int bits : 4;
  int plain;
  static int const kUndefined = 1;
  static constexpr int kDefined = 1;
  static int const kExternal;
};
constexpr bool unread(bool enabled)
{
  auto flags = Flags{};
  (void)flags.bits;
  (void)(enabled ? flags.bits : flags.bits);
  static_cast<void>(flags.kUndefined);
  (void)(0, flags.kUndefined);
  // warn: discards a value; use 'std::ignore = ...' instead
  (void)flags.plain;
  // warn: discards a value; use 'std::ignore = ...' instead
  (void)(flags.bits + flags.kUndefined);
  // warn: discards a value; use 'std::ignore = ...' instead
  (void)flags.kDefined;
  return true;
}
static_assert(unread(true));
