// SPDX-License-Identifier: MIT

// warn: uses trailing return type
auto next() -> int;
int current();
struct Reader
{
  // warn: uses trailing return type
  auto read() const -> int;
  auto deduced() const { return 1; }
};
auto get = []() -> int { return 1; };
template <class T> struct Box
{
  T item;
};
Box(int) -> Box<int>;
