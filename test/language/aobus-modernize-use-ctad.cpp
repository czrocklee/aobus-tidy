// SPDX-License-Identifier: MIT

template <class T> struct Box
{
  Box(T value);
};
struct Item
{
};
// warn: consider using CTAD
Box<Item> box = Box<Item>(Item());
