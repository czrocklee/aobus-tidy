// SPDX-License-Identifier: MIT

#include <memory>
#include <optional>

namespace pool
{
  struct Slot
  {
    bool ready;
  };
} // namespace pool

struct Slot
{
  bool ready;
};
struct ReadPermit
{
};

void inspect(int input, int* ptr)
{
  // warn: variable 'count' is only used inside the following 'if' statement
  auto count = input;
  if (count > 0)
  {
  }
  // warn: variable 'key' is only used inside the following 'switch' statement
  int key = input + 1;
  switch (key)
  {
  default:
    break;
  }
  // warn: prefer explicit init-statement style: if (auto var = expr; var)
  if (bool ready = input > 0)
  {
  }
  // warn: if (auto var = expr; var != 0)
  if (int n = input)
  {
  }
  // warn: if (auto var = expr; var != 0)
  if (double ratio = input / 2.0)
  {
  }
  // warn: if (auto var = expr; var != nullptr)
  if (auto field = &Slot::ready)
  {
  }
  // warn: if (auto* var = expr; var != nullptr)
  if (auto* p = ptr)
  {
  }
  if (auto* p = ptr; p != nullptr)
  {
  }

  int deliberatelyLongVariableName = input;
  if (deliberatelyLongVariableName > 0)
    return;

  int reused = input;
  if (reused > 0)
  {
  }
  (void)reused;

  static int saved = input;
  if (saved > 0)
    return;

  int first = input, last = input + 1;
  if (first < last)
    return;

  constexpr int limit = 1;
  if (input > limit)
  {
  }
}

void resources()
{
  using Entry = pool::Slot;
  Entry slot{};
  if (slot.ready)
  {
  }
  // warn: variable 'other' is only used inside the following 'if' statement
  Slot other{};
  if (other.ready)
  {
  }
  std::optional<ReadPermit> permit;
  if (permit.has_value())
  {
  }
  // warn: variable 'number' is only used inside the following 'if' statement
  std::optional<int> number;
  if (number.has_value())
  {
  }
  std::unique_ptr<int> owner;
  if (owner != nullptr)
  {
  }
}
