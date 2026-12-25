// SPDX-License-Identifier: MIT

#include <ctype.h>
#include <math.h>
#include <string.h>

double rounded(double value)
{
  // std:: gains these names in C++11.
  return ::round(value) + ::fmin(value, 1.0) + ::trunc(value) + ::isblank(' ');
}

size_t length(char const* text)
{
  // warn: C standard library function 'strlen' should use 'std::strlen'
  return ::strlen(text);
}
