// SPDX-License-Identifier: MIT

#include <time.h>

int now(timespec* ts)
{
  // warn: C standard library function 'timespec_get' should use 'std::timespec_get'
  return ::timespec_get(ts, TIME_UTC);
}
