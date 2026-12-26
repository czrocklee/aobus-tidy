// SPDX-License-Identifier: MIT

// option: CheckedFunctions=strlen;memcpy;printf

#include <cstdio>
#include <cstring>

#define LENGTH strlen

// warn at ::strlen: C standard library function 'strlen' should use 'std::strlen'
auto length = ::strlen("abc");
auto macroLength = ::LENGTH("abc");
auto size = std::strlen("abc");
namespace standard = std;
auto alias = standard::strlen("abc");
auto global = ::std::strlen("abc");
template <auto F> auto apply()
{
  return F("test");
}
auto result = apply<::strlen>();

int moveFile(char const* from, char const* to)
{
  // warn: C standard library function 'printf' should use 'std::printf'
  printf("%s", from);
  puts(to);
  fflush(stdout);
  return ::rename(from, to);
}

template <class T> void copy(T* out, T const* in)
{
  // warn: C standard library function 'memcpy' should use 'std::memcpy'
  memcpy(out, in, sizeof(T));
  std::memcpy(out, in, sizeof(T));
}
template void copy<int>(int*, int const*);
template void copy<double>(double*, double const*);
