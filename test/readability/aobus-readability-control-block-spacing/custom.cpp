// SPDX-License-Identifier: MIT

// option: TestBlockMacros=CASE;SCENARIO

// clang-format off: blank lines and directive continuations are test inputs.
#include "input/block.h"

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

void afterScope()
{
  {
    first();
  }
  try // warn: expected a blank line before 'try'
  {
    second();
  }
  catch (...)
  {
  }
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

void nested(int (&values)[3], int& n)
{
  for (int i = 0; i < 3; ++i)
    if (values[i] < 0)
      ++n;

  for (int value : values)
    while (n < value)
      ++n;

  if (n > 0)
    for (int value : values)
    {
      n += value;
    }
  else
    while (n < 0)
    {
      ++n;
    } // warn: expected a blank line after closing '}' of control block
  ++n;

  if (n > 1)
    [[likely]] while (n > 0)
    {
      --n;
    }
  else
    ++n;
  [[unlikely]] if (n < 0) // warn: expected a blank line before 'if'
    ++n;

  do
    if (n > 0)
    {
      --n;
    }
  while (n > 1);

  do
    while (n > 0)
    {
      --n;
    } // warn: expected a blank line after closing '}' of control block
  while (n > 1);
  ++n;

  while (n > 0)
    switch (n)
    {
      default: --n;
      // warn: expected a blank line after closing '}' of control block
    }
  while (n < 0) // warn: expected a blank line before 'while'
    ++n;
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

struct Queue
{
  void drain() { while (pop()) {} }
  void clear() { for (;;) { if (pop()) { return; } } }
  int skip() { pop(); if (pop()) { return 1; } return 0; }
  bool pop();
};

void oneLine(Queue& queue, int n)
{
  auto drain = [&] { while (queue.pop()) {} };
  auto sign = [](int x) { if (x > 0) { return 1; } return 0; };
  auto after = [&] { if (n > 0) { --n; } }; // The block that ends on this line contains the branch.
  drain();
  after();
  { if (n > 0) { --n; } }
  n = sign(n);
  { ++n; } if (n > 1) { --n; } // warn: expected a blank line before 'if'

  if (n > 2) { --n; } ++n; // warn: expected a blank line after closing '}' of control block
  --n;
}

// The function body is not a control block inside the function.
void functionTry(int& n)
try
{
  ++n;
  if (n > 0) // warn: expected a blank line before 'if'
  {
    --n;
  }
}
catch (...)
{
  --n;
}
void attached(int& n) try { --n; } catch (int) { ++n; }
struct Guarded
{
  int value;
  Guarded(int n) try : value{n}
  {
  }
  catch (...)
  {
  }
  int read();
};

void pragmas(int (&values)[3])
{
  int total = 0;

#pragma GCC ivdep
  for (int i = 0; i < 3; ++i)
  {
    total += values[i];
  }

  // Sum them again.
  #pragma omp parallel for \
    schedule(static)
  // Comments can separate them.
  for (int i = 0; i < 3; ++i)
  {
    total += values[i];
  }

#pragma clang loop unroll(full)
#pragma clang loop vectorize(enable)
  for (int i = 0; i < 3; ++i)
  {
    total += values[i];
  }

  ++total;
#pragma GCC unroll 4 // warn: expected a blank line before 'for'
  for (int i = 0; i < 3; ++i)
  {
    total += values[i];
  }

  ++total;
#pragma omp parallel for // warn: expected a blank line before 'for'
  for (int i = 0; i < 3; ++i)
  {
    total += values[i];
  }
}

// A pragma that ends something belongs to the code above it.
bool retry();
void endingPragmas(bool ready, int count)
{
#pragma pack(push, 1)
  struct Packet
  {
    char tag;
    int payload;
  };
#pragma pack(pop)

  if (ready)
  {
    --count;
  }

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunreachable-code"
  ++count;
#pragma clang diagnostic pop

#pragma clang loop unroll(disable)
  for (int i = 0; i < count; ++i)
  {
    retry();
  }

#pragma clang diagnostic push
  ++count;
#pragma clang diagnostic pop
  if (ready) // warn: expected a blank line before 'if'
  {
    --count;
  }

  ++count;
#pragma clang diagnostic push

  if (ready)
  {
    --count;
  }

#pragma clang diagnostic pop
}

// A label does not separate the statement from its loop or branch.
void labels(bool ready, int count)
{
  do
    next:
    if (count > 0) [[likely]]
    {
      --count;
      goto next;
    }
  while (retry());

  if (ready)
    again:
    while (retry())
    {
      ready = false;
    }
  else if (count > 0)
    goto again;

  if (ready)
    last:
    while (retry())
    {
      ready = false;
    } // warn: expected a blank line after closing '}'
  goto last;
}

// Naming the macro in a directive does not start a block.
#ifndef CASE
#define CASE(name) void name()
#endif
#undef CASE
#define CASE(name) \
  void CASE_##name() /* CASE */
#if defined(CASE) && \
  !defined(CASE_)
#endif
int next; CASE(last) {} // warn: expected a blank line before 'CASE'
// clang-format on

// A blank line after a comment also separates a pragma from the statement.
void separatedPragma(int count)
{
  ++count;
#pragma clang loop unroll(disable)
  // comment

  while (count > 0) // warn: comment should be directly above 'while'
  {
    --count;
  }

  ++count;
#pragma clang loop unroll(disable) // warn: expected a blank line before 'while'
  // comment
  while (count > 0)
  {
    --count;
  }
}

// A comment after code belongs to that code.
void trailingComments(int count)
{ // start
  if (count > 0)
  {
    --count;
  }

  ++count; // trailing
  // leading
  if (count > 0)
  {
    --count;
  }

  ++count; /* trailing */ // trailing
  /* leading */ // leading
  if (count > 0)
  {
    --count;
  }

  ++count; // trailing
  if (count > 0) // warn: expected a blank line before 'if'
  {
    --count;
  }

  ++count; // trailing

  if (count > 0)
  {
    --count;
  }
}

// A test block macro starts a statement.
int CASE = 1;
int useCase(int SCENARIO)
{
  ++CASE;
  (void)CASE;
  int const other = CASE * (SCENARIO);
  return CASE + SCENARIO + other;
}
