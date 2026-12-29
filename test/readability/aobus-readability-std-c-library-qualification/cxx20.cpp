// SPDX-License-Identifier: MIT

#include "../c-api.h"

namespace std
{
  using ::c8rtomb;
  using ::mbrtoc8;
}

void convert(char* out, char8_t* codeUnit)
{
  // warn: C standard library function 'c8rtomb' should use 'std::c8rtomb'
  (void)::c8rtomb(out, u8'a', nullptr);
  // warn: C standard library function 'mbrtoc8' should use 'std::mbrtoc8'
  (void)::mbrtoc8(codeUnit, "a", 1, nullptr);
}
