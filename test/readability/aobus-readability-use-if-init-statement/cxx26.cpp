// SPDX-License-Identifier: MIT

struct Point { int x, y; };
struct Rect { Point first, last; };

template <class T> constexpr int remaining(T input)
{
  auto [first, ...rest] = Point{input, 2};
  if (!first) return 0;
  return sizeof...(rest);
}
static_assert(remaining(1) == 1);

template <class T> constexpr int shadowed(T input)
{
  auto [...rest] = Rect{{input, 2}, {3, 4}};
  {
    auto [first, ...rest] = Rect{{input, 2}, {3, 4}};
    if (!first.x) return 0;
    return sizeof...(rest); // Moving the declaration would count the two outer bindings.
  }
}
static_assert(shadowed(1) == 1);

template <class T> constexpr int scoped(T input)
{
  // warn: variable [...] is only used inside the following 'if' statement
  auto [first, ...rest] = Rect{{input, 2}, {3, 4}};
  if (first.x) return sizeof...(rest);
  return 0;
}
static_assert(scoped(1) == 1);
