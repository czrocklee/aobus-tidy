// SPDX-License-Identifier: MIT

#include "../../c-api.h"

void finish(int code, void (*cleanup)())
{
  // warn: C standard library function 'at_quick_exit' should use 'std::at_quick_exit'
  if (::at_quick_exit(cleanup) == 0)
    // warn: C standard library function 'quick_exit' should use 'std::quick_exit'
    ::quick_exit(code);
  // warn: C standard library function '_Exit' should use 'std::_Exit'
  ::_Exit(code);
}
