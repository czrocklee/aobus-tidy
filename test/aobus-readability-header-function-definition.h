// SPDX-License-Identifier: MIT

#include "headers/block.h"

// warn: move non-trivial function definition
inline int sum(int a, int b)
{
  int value = a + b;
  return value;
}

// clang-format off: statement count is independent of physical line count.
inline int add(int a, int b)
{
  return a
       + b;
}

// warn: move non-trivial function definition
static int increment(int x) { ++x; return x; }
// clang-format on

struct Counter
{
  explicit Counter(int n) : value{n} {}
  Counter(Counter const&) = delete;
  ~Counter() = default;
  int value;
  void reset() { value = 0; }
  int next();
};

// warn: move non-trivial function definition
inline int Counter::next()
{
  ++value;
  return value;
}

extern "C"
{
  // warn: move non-trivial function definition
  inline void resetIfNegative(int* value)
  {
    if (*value < 0)
      *value = 0;
  }
}

template <class T> T compute(T x)
{
  auto y = x + x;
  return y;
}

template <>
// warn: move non-trivial function definition
inline int compute<int>(int x)
{
  auto y = x + x;
  return y;
}

template <class T> struct Box
{
  int size() const
  {
    int n = sizeof(T);
    return n;
  }
};

inline int instantiate()
{
  return compute(1L) + Box<int>{}.size();
}

constexpr int twice(int x)
{
  x += x;
  return x;
}

consteval int square(int x)
{
  x *= x;
  return x;
}

inline auto deduced(int x)
{
  ++x;
  return x;
}

inline decltype(auto) borrow(int& x)
{
  int& alias = x;
  return alias;
}

// warn: move non-trivial function definition
inline auto explicitResult(int x) -> int
{
  ++x;
  return x;
}

inline auto standalone = [](int x)
{
  ++x;
  return x;
};

// warn: move non-trivial function definition
inline int nestedLambda()
{
  return [] { return 1; }();
}

inline void localDeclaration()
{
  struct Local
  {
    int read();
  };
}

// warn: move non-trivial function definition
inline void localDefinition()
{
  struct Local
  {
    // warn: move non-trivial function definition
    int read()
    {
      int n = 1;
      return n;
    }
  };
}

SECTION(empty) {}

// warn: move non-trivial function definition
SCENARIO(generated)
{
  try
  {
    empty();
  }
  catch (...)
  {
  }
}
