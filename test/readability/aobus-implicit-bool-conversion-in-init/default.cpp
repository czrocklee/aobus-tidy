// SPDX-License-Identifier: MIT

struct Record
{
  int id;
};

struct Handle
{
  Handle() = default;
  Handle(Handle const&) = delete;
  explicit operator bool() const;
};

struct Number
{
  operator int() const;
};

#define IDENTITY(x) x
#define TEST_VALUE(x) if (auto value = x; value) {}
#define TEST_NAMED(name, x) if (auto name = x; name) {}
#define TEST_CONDITION(...) if (__VA_ARGS__) {}
#define DECLARE_VALUE(name, x) if (auto name = x) {}
#define GENERATED_NAME hidden

void conditions(int* input, int size, double ratio, bool active, Handle& handle)
{
  // warn at ptr: keep the declaration and append '; ptr != nullptr'
  if (auto* ptr = input) {}
  // warn: append '; field != nullptr'
  if (auto field = &Record::id) {}
  // warn: append '; count != 0'
  if (auto count = size) {}
  // warn: append '; fraction != 0'
  if (double fraction = ratio) {}
  // warn: keep the declaration and append '; local != 0'
  if (auto& local = size) { ++local; }
  if (auto& local = size; local != 0) { ++local; }
  if (bool ready = active) {}
  if (auto& local = handle) {}
  if (Number number{}) {}

  DECLARE_VALUE(named, input)
  TEST_CONDITION(auto ptr = input)
  if (auto GENERATED_NAME = input) {}
  if (int first = size; int second = first) {}
  if ((void)size; int count = size) {}
  while (int n = size) { break; }

  // LLVM's readability-implicit-bool-conversion handles these conversions.
  if (size) {}
  if (bool ready = size) {}
  if constexpr (constexpr int count = 1) {}
}

void references(int*& input, int (&array)[3])
{
  // warn: append '; ptr != nullptr'
  if (auto& ptr = input) { ptr = nullptr; }
  if (auto& data = array) {}
}

void test(int* input, int size, double ratio, bool active)
{
  // warn: use an explicit '!= nullptr' comparison instead
  if (auto ptr = input; ptr)
  {
  }
  // warn: use an explicit '!= nullptr' comparison instead
  if (auto field = &Record::id; field)
  {
  }
  // warn: use an explicit '!= 0' comparison instead
  if (auto n = size; n)
  {
  }
  // warn: use an explicit '!= 0' comparison instead
  if (auto n = ratio; n)
  {
  }
  // warn: use an explicit '!= 0' comparison instead
  if (auto n = size; IDENTITY(n))
  {
  }

  TEST_VALUE(input)
  TEST_VALUE(Handle{})
  // The macro names the variable and tests it with the same argument.
  TEST_NAMED(named, input)
  // warn: use an explicit '!= nullptr' comparison instead
  TEST_CONDITION(auto ptr = input; ptr)
  if (auto ptr = input; ptr != nullptr)
  {
  }
  if (auto field = &Record::id; field != nullptr)
  {
  }
  if (auto n = ratio; n != 0)
  {
  }
  if (Handle handle{}; handle)
  {
  }
  if (auto n = size; !n)
  {
  }
  if (auto n = size; size)
  {
  }
  if (auto flag = active; flag)
  {
  }
  if (auto n = size; n) // NOLINT(aobus-implicit-bool-conversion-in-init)
  {
  }
  // warn: use an explicit '!= nullptr' comparison instead
  if (auto p = input; p) // NOLINT(aobus-modernize-use-starts-with)
  {
  }
}

template <typename T> void checkValue(T input)
{
  if (auto value = input) {}
  if (auto* ptr = &input) {}
  if (auto value = input; value)
  {
  }
}

template void checkValue<int>(int);
template void checkValue<int*>(int*);
template void checkValue<bool>(bool);

template <class T> constexpr bool fixedCondition(T input)
{
  // warn: keep the declaration and append '; value != 0'
  if (int value = input)
    return true;
  return false;
}
static_assert(!fixedCondition(0.5));
static_assert(fixedCondition(short{1}));

// A comparison would call the operator of the enumeration.
enum Status
{
  Success,
  Failed
};
bool operator!=(Status, int) = delete;
namespace mode
{
  enum Mode
  {
    Off,
    On
  };
  bool operator==(Mode, int) = delete;
  enum Plain
  {
    None,
    Some
  };

  // Zero cannot deduce Box<T>, or implicitly construct the non-deduced ExplicitBox.
  template <class T> struct Box { Box(int); };
  template <class T> bool operator!=(T, Box<T>);
  template <class T> struct ExplicitBox { explicit ExplicitBox(int); };
  template <class T> bool operator!=(T value, ExplicitBox<decltype(value)>);
  static_assert(Some != 0);
} // namespace mode

namespace unrelated
{
  template <class T> struct Box {};
  template <class T> bool operator==(Box<T> const&, Box<T> const&);
  template <class T> bool operator!=(T, Box<T> const&);
} // namespace unrelated

namespace flags
{
  enum Flags { Off, On };
  template <class T> struct Mask { Mask(int); };
  template <class T> bool operator!=(T value, Mask<decltype(value)>);

  void local(mode::Plain plain)
  {
    if (auto code = plain) {}
  }
} // namespace flags

namespace outer
{
  namespace inner
  {
    void before(mode::Plain plain)
    {
      // warn: append '; code != 0'
      if (auto code = plain) {}
    }
  }

  using namespace flags;
  namespace inner
  {
    void after(mode::Plain plain)
    {
      if (auto code = plain; code) {}
    }
  }
} // namespace outer

void imported(mode::Plain plain)
{
  {
    using flags::operator!=;
    if (auto code = plain; code) {}
  }
  // warn: append '; code != 0'
  if (auto code = plain) {}
  using namespace flags;
  if (auto code = plain) {}
}

void labeledImports(int selector, mode::Plain plain)
{
  switch (selector)
  {
    case 0:
      // warn: append '; code != 0'
      if (auto code = plain) {}
      break;
    case 1:
    default:
      using flags::operator!=;
      if (auto code = plain) {}
  }
  // warn: append '; code != 0'
  if (auto code = plain) {}
  again:
    using namespace flags;
  if (auto code = plain; code) {}
}

void enumerations(Status status, mode::Mode mode, mode::Plain plain, flags::Flags input)
{
  // T comes from the first argument. Converting zero to Mask<Flags> makes != ambiguous.
  if (auto flags = input) {}
  if (auto flags = input; flags) {}
  if (auto code = status) {}
  if (auto code = mode) {}
  // warn: append '; code != 0'
  if (auto code = plain) {}
  if (auto code = status; code)
  {
  }
  if (auto code = mode; code)
  {
  }
  // warn: use an explicit '!= 0' comparison instead
  if (auto code = plain; code)
  {
  }
}
