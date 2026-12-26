// SPDX-License-Identifier: MIT

struct Slot
{
};
bool available(Slot const&);
void run(int input)
{
  Slot first{};
  if (available(first))
    return;
  // warn: variable 'deliberatelyLongVariableName' is only used inside
  int deliberatelyLongVariableName = input;
  if (deliberatelyLongVariableName > 0)
    return;
  // warn: variable 'slot' is only used inside the following 'if' statement
  Slot slot{};
  if (available(slot))
    return;
}

struct Point { int x, y; };
struct Rect { Point first, last; };
struct Frame { Rect bounds; };
constexpr int width(Frame input)
{
  // warn: variable 'frame' is only used inside the following 'if' statement
  Frame const frame = input;
  if (frame.bounds.first.x < frame.bounds.last.x)
    return frame.bounds.last.x - frame.bounds.first.x;
  return 0;
}
static_assert(width({{{1, 2}, {4, 5}}}) == 3, "nested value read");

#if __cplusplus >= 201703L
constexpr int height(Rect input)
{
  // warn: variable [...] is only used inside the following 'if' statement
  auto [first, last] = input;
  if (first.y < last.y) return last.y - first.y;
  return 0;
}
constexpr int scopedHeight(Rect input)
{
  if (auto [first, last] = input; first.y < last.y) return last.y - first.y;
  return 0;
}
constexpr Rect sample{{1, 2}, {4, 5}};
static_assert(height(sample) == 3 && scopedHeight(sample) == 3);

void arrayBindings()
{
  Point points[1]{};
  // warn: variable [...] is only used inside the following 'if' statement
  auto [point] = points;
  if (point.x) return;
  Rect rectangles[1]{};
  auto [rect] = rectangles;
  if (rect.first.x) return;
  return;
}
#endif
