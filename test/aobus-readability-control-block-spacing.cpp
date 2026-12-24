// SPDX-License-Identifier: MIT

// clang-format off: blank lines and directive continuations are test inputs.
#include "headers/block.h"

SCENARIO(first) {}
SCENARIO(second) {} // warn: expected a blank line before 'SCENARIO'
SECTION(other) {}

SCENARIO(separated) {}

void branches(int& n)
{
  ++n;
  if (n < 0) // warn: expected a blank line before 'if'
  {
    n = -n;
  }
  else if (n == 0)
  {
    return;
  }
  else
  {
    --n;
  } // warn: expected a blank line after closing '}' of control block
  n *= 2;
  try // warn: expected a blank line before 'try'
  {
    first();
  }
  catch (int)
  {
    n = 0;
  }
  catch (...)
  {
    n = -1;
  } // warn: expected a blank line after closing '}' of control block
  ++n;
}

void loops(int (&values)[3])
{
  int total = 0;
  for (int n : values) // warn: expected a blank line before 'for'
  {
    total += n;
  } // warn: expected a blank line after closing '}' of control block
  values[0] = total;

  for (int i = 0; i < 3; ++i)
  {
    ++values[i];
  } // warn: expected a blank line after closing '}' of control block
  --total;
  while (total > 0) // warn: expected a blank line before 'while'
  {
    --total;
  }

  do
  {
    ++total;
  } // warn: expected a blank line after closing '}' of control block
  while (total < 3);
  values[1] = total;
  switch (total) // warn: expected a blank line before 'switch'
  {
    case 3:
      if (values[2] == 0)
      {
        return;
      }

      break;
    default: break;
  } // warn: expected a blank line after closing '}' of control block
  values[2] = 0;
}

void loopBoundaries(int& n)
{
  if (n < 0)
  {
    n = -n;
    // warn: expected a blank line after closing '}' of control block
  }
  while (n > 3) // warn: expected a blank line before 'while'
  {
    --n;
  }

  do
  {
    ++n;
  } while (n < 7 &&
           n != 0);

  --n;

  do
  {
    ++n;
  } // warn: expected a blank line after closing '}' of control block
  while (n < 7 &&
         n != 0);
  --n;
}

void blockEdges(int& n)
{

  n *= 2; // warn: do not put blank lines at the start of a block
  ++n;
  // Stop at zero.
  if (n == 0)
  {
    return;
  }

  // Consume the rest.

  while (n > 0) // warn: comment should be directly above 'while' without a blank line
  {
    --n;
  }

} // warn: do not put blank lines at the end of a block

#define STOP_IF_ZERO(n) if (!(n)) { return; }

void boundaries(int& n)
{
  ++n;
  STOP_IF_ZERO(n)
  --n;
/* leading comment */ #if defined(__cplusplus) && \
                         1
  if (n < 0)
  {
    n = 0;
  }
# /* trailing boundary */ endif
#if 0
#elifdef __cplusplus
  if (n == 0)
  {
    ++n;
  } // warn: expected a blank line after closing '}' of control block
  n *= 2;
  if (n < 0) // warn: expected a blank line before 'if'
  {
    return;
  }
#else
#endif

#define LIMIT 3
  if (n > LIMIT) // warn: expected a blank line before 'if'
  {
    n = LIMIT;
  } // warn: expected a blank line after closing '}' of control block
#undef LIMIT

  // A null directive cannot take the following C++ keyword as its name.
#
  if (n == 1) // warn: expected a blank line before 'if'
  {
    ++n;
  } // warn: expected a blank line after closing '}' of control block
#
  --n;
}
// clang-format on
