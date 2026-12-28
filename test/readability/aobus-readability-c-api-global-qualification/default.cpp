// SPDX-License-Identifier: MIT

#include "../c-api.h"

#include <cstdio>
#include <type_traits>

#define SEND send_message

extern "C" void local();
void run()
{
  // warn: external C library function 'send_message' must use global qualification '::send_message'
  send_message();
  ::send_message();
  // warn: external C library function 'send_message' must use global qualification '::send_message'
  (send_message)();
  (SEND)();
  local();
  // warn: external C library function 'move' must use global qualification '::move'
  move();
  // warn: external C library function 'call_once' must use global qualification '::call_once'
  call_once();
  // warn: external C library function 'tm' must use global qualification '::tm'
  tm();
  (void)rename("before", "after");
  printf("message");
  puts("message");
  fflush(stdout);
}

template <class T> void transmit(T const& data)
{
  // warn: external C library function 'send_bytes' must use global qualification '::send_bytes'
  send_bytes(&data);
  ::send_bytes(&data);
}
template void transmit<int>(int const&);
template void transmit<double>(double const&);

template <auto F> void invoke()
{
  F();
}
template void invoke<send_message>();

namespace app
{
  struct Handle
  {
  };
  void release_handle(Handle);
} // namespace app

// ::release_handle would not find the overload for app::Handle.
template <class T> void drop(T value)
{
  release_handle(value);
}
template void drop<int>(int);
template void drop<app::Handle>(app::Handle);

void beforeDefinition() { declared_here(); }
extern "C" void declared_here() {}
void afterDefinition() { declared_here(); }

void encode(char* out)
{
  (void)c8rtomb(out, u8'a', nullptr);
}

// Argument-dependent lookup finds the friend when a Token is shown.
template <class T> struct Token
{
  friend int show_object(Token const*) { return 1; }
};
template <class T> int show(T const& value)
{
  return show_object(&value);
}

// Global qualification also finds the overloads that a using declaration did not import.
namespace imported
{
  using ::choose_size;
  using ::only_size;
} // namespace imported
long choose_size(char const*, unsigned long = 0);
namespace imported
{
  static_assert(std::is_same_v<decltype(choose_size("a")), int>);
  static_assert(std::is_same_v<decltype(::choose_size("a")), long>);
  int choose(int value)
  {
    // warn: external C library function 'choose_size' must use global qualification '::choose_size'
    choose_size(&value);
    // warn: external C library function 'only_size' must use global qualification '::only_size'
    only_size("a");
    // warn: external C library function 'take_pair' must use global qualification '::take_pair'
    take_pair({1, 2});
    return choose_size("a");
  }
  template <class T> int chooseLater()
  {
    // warn: external C library function 'only_size' must use global qualification '::only_size'
    only_size("a", sizeof(T));
    return choose_size("a", sizeof(T));
  }
} // namespace imported

// The global scope also has overloads that only differ in what a pointer points to.
namespace overloaded
{
  using ::parse_any;
  using ::parse_text;
} // namespace overloaded
int parse_text(char*) noexcept;
int parse_any(int*) noexcept;
namespace overloaded
{
  static_assert(!noexcept(parse_text((char*)0)) && noexcept(::parse_text((char*)0)));
  static_assert(!noexcept(parse_any((int*)0)) && noexcept(::parse_any((int*)0)));
  void parse(char* text, char const* constant, int* number)
  {
    parse_text(text);
    parse_any(number);
    // warn: external C library function 'parse_text' must use global qualification '::parse_text'
    parse_text(constant);
    // warn: external C library function 'parse_any' must use global qualification '::parse_any'
    parse_any(text);
  }
} // namespace overloaded
