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
