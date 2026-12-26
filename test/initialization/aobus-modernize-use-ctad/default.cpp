// SPDX-License-Identifier: MIT

struct Item
{
};
namespace net
{
  template <class T> struct Box
  {
    explicit Box(T) {}
  };
} // namespace net
// warn: consider using CTAD
net::Box<Item> candidate{Item{}};
net::Box good{Item{}};
