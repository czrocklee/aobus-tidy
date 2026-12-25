// SPDX-License-Identifier: MIT

#include "../../c-api.h"

void encode(char* out)
{
  // warn: C standard library function 'c8rtomb' should use 'std::c8rtomb'
  (void)::c8rtomb(out, u8'a', nullptr);
}
