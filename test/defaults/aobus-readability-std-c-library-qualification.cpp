// SPDX-License-Identifier: MIT

#include <cstdio>
#include <cstring>

int moveFile(char const* from, char const* to)
{
  // warn: C standard library function 'rename' should use 'std::rename'
  return ::rename(from, to);
}
int moveAgain(char const* from, char const* to)
{
  return std::rename(from, to);
}

template <class T> void copy(T* out, T const* in)
{
  // warn: C standard library function 'memcpy' should use 'std::memcpy'
  memcpy(out, in, sizeof(T));
}
template void copy<int>(int*, int const*);
