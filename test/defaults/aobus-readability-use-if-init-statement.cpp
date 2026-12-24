// SPDX-License-Identifier: MIT

struct Slot
{
};
bool available(Slot const&);
void run(int input)
{
  // warn: variable 'slot' is only used inside the following 'if' statement
  Slot slot{};
  if (available(slot))
    return;
  // warn: variable 'deliberatelyLongVariableName' is only used inside
  int deliberatelyLongVariableName = input;
  if (deliberatelyLongVariableName > 0)
    return;
}
