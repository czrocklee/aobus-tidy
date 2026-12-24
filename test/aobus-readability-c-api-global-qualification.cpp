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
  (void)rename("before", "after");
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
