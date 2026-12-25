// SPDX-License-Identifier: MIT

#include "c-api.h"

#include <cstdio>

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
