// SPDX-License-Identifier: MIT

#include "input/block.h"

#include <coroutine>

struct Task
{
  struct promise_type
  {
    Task get_return_object();
    std::suspend_never initial_suspend() noexcept;
    std::suspend_never final_suspend() noexcept;
    void return_void();
    void unhandled_exception();
  };
};

inline Task ready() { co_return; }

// warn at wait: move non-trivial function definition 'wait'
inline Task wait()
{
  co_await std::suspend_always{};
  co_return;
}

// warn at sum: move non-trivial function definition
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

// warn: simplify the body of 'increment' in the header
static int increment(int x) { ++x; return x; }
// clang-format on

static int nextSerial();
// warn: simplify the body of 'nextSerial' in the header
int nextSerial()
{
  static int serial = 0;
  return ++serial;
}

struct Counter
{
  explicit Counter(int n) : value{n} {}
  Counter(Counter const&) = delete;
  ~Counter() = default;
  int value;
  void reset() { value = 0; }
  int next();
  // warn: move non-trivial function definition 'step'
  static int step(int x)
  {
    ++x;
    return x;
  }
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
  friend bool operator==(Box const& a, Box const& b)
  {
    int size = a.size();
    return size == b.size();
  }

  int size() const
  {
    int n = sizeof(T);
    return n;
  }
};

inline bool compare(Box<int> a, Box<int> b) { return a == b; }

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
  // A local class cannot define its methods elsewhere. The enclosing function counts as one definition.
  struct Local
  {
    int read()
    {
      int n = 1;
      return n;
    }
  };
}

inline auto localResult()
{
  struct Local
  {
    int read()
    {
      int n = 1;
      return n;
    }
  };
  return Local{};
}

// Outside the class, only the specialization of a plain class can be named.
template <class T> struct Sized
{
  template <class U> int size();
  template <> int size<int>()
  {
    int n = sizeof(T);
    return n;
  }
  struct Nested
  {
    template <class U> int size();
    template <> int size<int>()
    {
      int n = sizeof(T);
      return n;
    }
  };
};
inline int instantiated()
{
  return Sized<char>{}.size<int>() + Sized<char>::Nested{}.size<int>();
}
template <> struct Sized<int>
{
  template <class U> int size();
  template <>
  // warn: move non-trivial function definition
  int size<int>()
  {
    int n = 1;
    return n;
  }
};
struct Plain
{
  template <class U> int size();
  template <>
  // warn: move non-trivial function definition
  int size<int>()
  {
    int n = 1;
    return n;
  }
};

// The attribute needs the body in every caller.
[[gnu::always_inline]] inline int inlined(int x)
{
  ++x;
  return x;
}

struct Fast
{
  int read();
  __attribute__((always_inline)) int peek()
  {
    int n = 1;
    return n;
  }
};
[[gnu::always_inline]] inline int Fast::read()
{
  int n = 1;
  return n;
}

// warn: move non-trivial function definition
[[gnu::noinline]] inline int outlined(int x)
{
  ++x;
  return x;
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

// Nothing outside an unnamed class can name its functions.
inline struct
{
  int read(int x)
  {
    ++x;
    return x;
  }
  struct Named
  {
    int read(int x)
    {
      ++x;
      return x;
    }
  } nested;
} unnamed;
typedef struct Tagged
{
  // warn: move non-trivial function definition
  int read(int x)
  {
    ++x;
    return x;
  }
} Alias;
namespace
{
  struct Internal
  {
    // warn: simplify the body of 'read' in the header
    int read(int x)
    {
      ++x;
      return x;
    }
  };
} // namespace

// warn: simplify the body of 'readInternal' in the header
inline int readInternal(Internal value)
{
  int result = value.read(1);
  return result;
}
