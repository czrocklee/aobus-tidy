// SPDX-License-Identifier: MIT

#include <tuple>

int read();
void flush();
void ignore(int value, [[maybe_unused]] int other)
{
  // warn: suppresses unused warnings; use [[maybe_unused]]
  (void)value;
  (void)other;
  // warn: 'std::ignore = value' suppresses unused warnings; use [[maybe_unused]]
  std::ignore = value;
  std::ignore = read();

  // warn: discards a value; use 'std::ignore = ...' instead
  static_cast<void>(read());
  static_cast<void>(flush());
  (void)flush();
}
