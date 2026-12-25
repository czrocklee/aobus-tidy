// SPDX-License-Identifier: MIT

struct Counter
{
  explicit Counter(int start);
};
void read(int start)
{
  // warn: use brace initialization 'counter{...}' instead of parentheses
  Counter counter(start);
}
