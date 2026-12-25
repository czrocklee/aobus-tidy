// SPDX-License-Identifier: MIT

struct Item
{
  explicit Item(int value);
};
void read(int value)
{
  // warn: use 'auto item = Type{...}' instead of explicit type initialization
  Item item{value};
}
