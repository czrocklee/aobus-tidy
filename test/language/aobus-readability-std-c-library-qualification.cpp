// SPDX-License-Identifier: MIT

#include <stdlib.h>
#include <time.h>

void* allocate()
{
  // warn: C standard library function 'aligned_alloc' should use 'std::aligned_alloc'
  return ::aligned_alloc(16, 32);
}

int now(timespec* ts)
{
  // warn: C standard library function 'timespec_get' should use 'std::timespec_get'
  return ::timespec_get(ts, TIME_UTC);
}
