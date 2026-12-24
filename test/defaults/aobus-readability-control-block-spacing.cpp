// SPDX-License-Identifier: MIT

#include "../headers/block.h"

SCENARIO(first) {}
SCENARIO(second) {}
void run(bool ready)
{
  if (ready)
  {
    return;
  } // warn: expected a blank line after closing '}' of control block
  ready = true;
}
