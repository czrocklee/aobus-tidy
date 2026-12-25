// SPDX-License-Identifier: MIT

#include <array>
#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <type_traits>

// warn: use std::to_array<T>({...}) instead of std::array
constexpr std::array<int, 2> values{1, 2};
#if __cplusplus >= 202002L
constexpr auto deduced = std::to_array({1, 2});
static_assert(std::is_same_v<decltype(std::to_array<const int>({1, 2})), std::array<int, 2>>);
#endif
std::array<int, 0> empty{{}};
std::array<int, 3> buffer{};
std::array<int, 3> partial{1, 2};
std::array<int, 4> nested{{1, 2}};
constexpr std::array simple{1, 2};
// warn: use std::to_array<T>({...}) instead of std::array
std::array<int, 2> full{{1, 2}};
std::array<int, 2> copy = full;
// warn: use std::to_array<T>({...}) instead of std::array
auto explicitArray = std::array<int, 2>{1, 2};
auto deducedArray = std::array{1, 2};
auto partialArray = std::array<int, 3>{1, 2};

struct Point { int x, y; };
constexpr std::array<Point, 2> points = {{1, 2}};
static_assert(points[0].y == 2 && points[1].y == 0);
std::array<Point, 2> flattened{1, 2, 3, 4};
// warn: use std::to_array<T>({...}) instead of std::array
std::array<Point, 2> complete{{{1, 2}, {3, 4}}};
// warn: use std::to_array<T>({...}) instead of std::array
constexpr std::array<Point, 1> single = {{1, 2}};
#if __cplusplus >= 202002L
static_assert(std::to_array<Point>({{1, 2}}).size() == single.size());
#endif
std::array<const int, 2> immutable{1, 2};
std::array<volatile int, 2> observable{1, 2};
std::array<int[2], 2> matrix{{{1, 2}, {3, 4}}};
// warn: use std::to_array<T>({...}) instead of std::array
std::array<const int*, 2> pointers{nullptr, nullptr};

template <std::size_t N> constexpr auto extent()
{
  std::array<int, N> variable{1, 2, 3};
  // warn: use std::to_array<T>({...}) instead of std::array
  std::array<int, 3> fixed{1, 2, 3};
  return variable.size() + fixed.size();
}
static_assert(extent<3>() == 6);
static_assert(extent<5>() == 8);

struct Node
{
  int value;
  int* address = &value;
};
constexpr int readNode()
{
  auto nodes = std::array<Node, 1>{{{42}}};
  return *nodes[0].address;
}
static_assert(readNode() == 42);

struct Row { int count; std::initializer_list<int> ids; };
struct Ref { int const& value; };
struct Entry { int id; Ref ref; };
struct Wrapper { Node node; };
constexpr int nestedMembers()
{
  std::array<Row, 1> rows = {{2, {1, 2}}};
  std::array<Entry, 1> entries = {{9, {7}}};
  auto nodes = std::array<Wrapper, 1>{{{{42}}}};
  return *rows[0].ids.begin() + entries[0].ref.value + *nodes[0].node.address;
}
static_assert(nestedMembers() == 50);

struct ExplicitMove
{
  ExplicitMove(int);
  explicit ExplicitMove(ExplicitMove&&);
};
static_assert(std::is_move_constructible_v<ExplicitMove> && !std::is_convertible_v<ExplicitMove&&, ExplicitMove>);
auto explicitMove = std::array<ExplicitMove, 2>{1, 2};

struct RuntimeMove
{
  constexpr RuntimeMove(int) {}
  RuntimeMove(RuntimeMove&&);
};
constexpr auto constant = std::array<RuntimeMove, 2>{1, 2};
auto runtime = std::array<RuntimeMove, 2>{1, 2};

struct Fixed
{
  Fixed(int);
  Fixed(Fixed const&) = delete;
};
struct Movable
{
  Movable(int);
  Movable(Movable&&);
};
static_assert(!std::is_move_constructible_v<Fixed>);
std::array<Fixed, 2> fixed{1, 2};
std::array<Movable, 2> moved{1, 2};
std::array repeated{Movable{1}, Movable{2}};
// warn: use std::to_array<T>({...}) instead of std::array
std::array repeatedPoints{Point{1, 2}, Point{3, 4}};

// Without <T>, the elements would determine another type.
#if __cplusplus >= 202002L
static_assert(sizeof(std::to_array({0xDE, 0xAD})) == 2 * sizeof(int));
static_assert(!std::is_same_v<decltype(std::to_array({1, 2})), std::array<double, 2>>);
#endif
// warn: use std::to_array<T>({...}) instead of std::array
std::array<std::uint8_t, 2> bytes{0xDE, 0xAD};
// warn: use std::to_array<T>({...}) instead of std::array
std::array<double, 2> ratios{1, 2};

// Only the definition has an initializer to change.
extern std::array<int, 2> const external;
// warn: use std::to_array<T>({...}) instead of std::array
std::array<int, 2> const external{1, 2};
struct Table
{
  static std::array<int, 2> const kValues;
};
// warn: use std::to_array<T>({...}) instead of std::array
std::array<int, 2> const Table::kValues{1, 2};

// The elements would be created before the variable.
constexpr int next()
{
  std::array<int, 2> steps{1, steps[0] + 1};
  return steps[1];
}
static_assert(next() == 2);

// A single field can take the place of each element, but to_array does not see the element then.
struct Single
{
  int value;
};
struct Named
{
  int value;
};
void ownName()
{
  // A variable with a deduced type cannot appear in its own initializer.
  std::array<int, 1> size{static_cast<int>(sizeof(decltype(size)))};
  std::array<int, 1> value{std::integral_constant<int, sizeof(value)>::value};
  // warn: use std::to_array
  std::array<int, 1> other{static_cast<int>(sizeof(decltype(size)))};
  std::array<Named, 1> Named{{{1}}};
}
void elidedFields()
{
  std::array<Single, 2> flat{1, 2};
  std::array<Single, 2> nested{{1, 2}};
  std::array<Single, 2> mixed{{{1}, 2}};
  // warn: use std::to_array<T>
  std::array<Single, 2> braced{{{1}, {2}}};
  // warn: use std::to_array<T>
  std::array<Single, 2> named{Single{1}, Single{2}};
}
