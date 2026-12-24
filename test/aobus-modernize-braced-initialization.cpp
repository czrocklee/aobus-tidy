// SPDX-License-Identifier: MIT

#include <initializer_list>
#include <string>
#include <vector>

struct Point
{
  explicit Point(int);
};
struct Choice
{
  Choice(int);
  Choice(std::initializer_list<int>);
};
struct Collection
{
  Collection(int, int);
  template <class T> Collection(std::initializer_list<T>);
};
struct Derived : Collection
{
  Derived() : Collection(1, 2), member(3, 4) {}
  Collection member;
};
struct Shape : Point
{
  Shape()
      // warn: use brace initialization 'Point{...}'
      : Point(1),
        // warn: use brace initialization 'origin{...}'
        origin(2)
  {
  }
  Point origin;
};

#define DECLARE_ORIGIN(name) Point name(1)
void draw()
{
  // warn: use brace initialization
  Point origin(0);
  Point next{1};
  using X = int;
  // warn: use brace initialization 'wrapped{...}'
  Point wrapped(X{2});
  Point alreadyBraced{X{2}};
  DECLARE_ORIGIN(generated);
  // warn: use brace initialization
  auto name = std::string("badge");
  // warn: use brace initialization
  auto copy = std::string(name);
  // warn: use brace initialization
  auto* allocated = new std::string("badge");
  delete allocated;
  auto repeated = std::string(10, 'x');
  auto range = std::string(name.begin(), name.end());
  auto scalar = int(1.5);
  Choice keep(2);
  Collection sizes(3, 4);
  auto temp = Collection(3, 4);
  auto* heap = new Collection(3, 4);
  delete heap;
  auto buffer = std::vector<int>(10, 2);
  struct Size
  {
    operator std::size_t() const { return 4; }
  };
  auto counted = std::vector<int>(Size{});
}
