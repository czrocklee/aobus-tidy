// SPDX-License-Identifier: MIT

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

void reportError(int code)
{
  // warn: C standard library function 'printf' should use 'std::printf'
  printf("error %d", code);
  // warn: C standard library function 'puts' should use 'std::puts'
  ::puts("failed");
  // warn: C standard library function 'fflush' should use 'std::fflush'
  fflush(stdout);
  // warn: C standard library function 'strerror' should use 'std::strerror'
  std::puts(strerror(code));
  // warn: C standard library function 'getenv' should use 'std::getenv'
  if (getenv("ABORT"))
    // warn: C standard library function 'abort' should use 'std::abort'
    abort();
  // warn: C standard library function 'exit' should use 'std::exit'
  exit(code);
}

void cleanup(char const* path)
{
  // warn: C standard library function 'remove' should use 'std::remove'
  ::remove(path);
}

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

namespace fixed
{
  struct Fixed
  {
    int raw;
  };
  constexpr Fixed abs(Fixed value) { return {value.raw < 0 ? -value.raw : value.raw}; }
} // namespace fixed

// std::abs would not find fixed::abs.
template <class T> T magnitude(T value)
{
  using std::abs;
  return abs(value);
}
int magnitudes = magnitude(-3) + magnitude(fixed::Fixed{-2}).raw;

std::size_t imported(char const* text)
{
  using std::strlen;
  return strlen(text);
}

namespace app
{
  namespace std { int strlen(char const*); }
  auto length(char const* text) { return ::strlen(text); }
} // namespace app

template <class std> auto templateLength(std text) { return ::strlen(text); }
template auto templateLength(char const*);

void localNames(char const* text)
{
  {
    namespace std = app::std;
    (void)::strlen(text);
  }
  if (using std = int; ::strlen(text)) {}
  int std = 0;
  // A value cannot hide a namespace before '::'.
  // warn: C standard library function 'strlen' should use 'std::strlen'
  (void)::strlen(text);
}

void overloads(float narrow, double wide, int whole)
{
  // The std:: overload returns float, so the replacement can change the type and the value.
  // libc++ and MSVC STL also declare it in the global namespace.
#if !defined(_LIBCPP_VERSION) && !defined(_MSVC_STL_VERSION)
  static_assert(sizeof(::sqrt(narrow)) >= sizeof(std::sqrt(narrow)) && sizeof(std::sqrt(narrow)) == sizeof(float));
  (void)::sqrt(narrow);
  (void)::abs(-2.5);
#endif
  // warn: C standard library function 'sqrt' should use 'std::sqrt'
  (void)::sqrt(wide);
  // warn: C standard library function 'abs' should use 'std::abs'
  (void)::abs(whole);
}

void constCorrect(char* text)
{
  // warn: C standard library function 'strchr' should use 'std::strchr'
  (void)::strchr(text, 'a');
  // warn: C standard library function 'strstr' should use 'std::strstr'
  (void)::strstr(text, "a");
  // warn: C standard library function 'memchr' should use 'std::memchr'
  (void)::memchr(text, 'a', 1);
}

struct Number
{
  operator int() const;
  operator float() const;
  operator double() const;
};
void conversions(Number number, double wide)
{
  // The std:: overloads would make these ambiguous. libc++ and MSVC STL also declare them globally.
#if !defined(_LIBCPP_VERSION) && !defined(_MSVC_STL_VERSION)
  (void)::acos(number);
  (void)::abs(number);
#endif
  // warn: C standard library function 'acos' should use 'std::acos'
  (void)::acos(double{number});
  // warn: C standard library function 'acos' should use 'std::acos'
  (void)::acos((wide));
}
