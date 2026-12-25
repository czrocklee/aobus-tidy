// SPDX-License-Identifier: MIT

struct Record
{
  int id;
};

struct Handle
{
  explicit operator bool() const;
};

#define IDENTITY(x) x
#define TEST_VALUE(x) if (auto value = x; value) {}
#define TEST_NAMED(name, x) if (auto name = x; name) {}
#define TEST_CONDITION(...) if (__VA_ARGS__) {}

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
  if (auto value = input; value)
  {
  }
}

template void checkValue<int>(int);
template void checkValue<int*>(int*);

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
} // namespace mode
void enumerations(Status status, mode::Mode mode, mode::Plain plain)
{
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
