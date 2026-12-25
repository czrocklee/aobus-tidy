// SPDX-License-Identifier: MIT

struct Slot
{
};
bool available(Slot const&);
void run(int input)
{
  Slot first{};
  if (available(first))
    return;
  // warn: variable 'deliberatelyLongVariableName' is only used inside
  int deliberatelyLongVariableName = input;
  if (deliberatelyLongVariableName > 0)
    return;
  // warn: variable 'slot' is only used inside the following 'if' statement
  Slot slot{};
  if (available(slot))
    return;
}
