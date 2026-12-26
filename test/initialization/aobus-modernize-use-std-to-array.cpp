// SPDX-License-Identifier: MIT

#include <array>
#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <type_traits>
#include <utility>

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

struct Rect { Point first, last; };
enum class Color { red, blue };
struct Tile { Rect bounds; Color color; };
static_assert(std::is_trivial_v<Tile> && std::is_aggregate_v<Tile>);
// warn: use std::to_array<T>({...}) instead of std::array
constexpr std::array<Rect, 2> regions{{{{1, 2}, {3, 4}}, {{5, 6}, {7, 8}}}};
// warn: use std::to_array<T>({...}) instead of std::array
constexpr std::array tiles{Tile{regions[0], Color::red}, Tile{regions[1], Color::blue}};
#if __cplusplus >= 202002L
constexpr auto transferred = std::to_array<Tile>({{regions[0], Color::red}, {regions[1], Color::blue}});
static_assert(std::is_same_v<decltype(transferred), decltype(tiles)>);
static_assert(transferred[0].bounds.first.y == 2 && transferred[1].bounds.last.x == 7 &&
              transferred[1].color == Color::blue);
#endif
std::array<Rect, 2> unfinished{Rect{}};
std::array<const Rect, 1> immutableRect{Rect{}};
#define DECLARE_REGION(name) std::array<Rect, 1> name{Rect{}}
DECLARE_REGION(generated);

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

// Even a trivial member can publish its address when constructed in place.
struct Registered
{
  int value;
  Registered() = default;
  constexpr Registered(int n, int*& saved) : value(n) { saved = &value; }
};
struct Record { Registered member; };
static_assert(std::is_aggregate_v<Record> && std::is_trivial_v<Record>);
constexpr int registeredValue()
{
  int* saved = nullptr;
  std::array<Record, 1> records{Record{{42, saved}}};
  return *saved;
}
static_assert(registeredValue() == 42);

template <class T> struct Box { T value; };
struct Link { Link* next; };
struct Signal { volatile int value; };
struct Derived : Point {};
struct Variant { union { int number; double ratio; }; };
std::array<Box<Link>, 1> links{Box<Link>{}};
std::array<Box<Signal>, 1> signals{Box<Signal>{}};
std::array<Box<Derived>, 1> derived{Box<Derived>{}};
std::array<Box<Variant>, 1> variants{Box<Variant>{}};
std::array<Box<int[2]>, 1> arrays{Box<int[2]>{}};
std::array<std::pair<int, int>, 1> pairs{std::pair{1, 2}};
std::array<std::string_view, 1> views{"text"};

// Point is a field of Box<Point>, not an explicitly written element.
std::array<Box<Point>, 2> elided{Point{1, 2}, Point{3, 4}};
// warn: use std::to_array<T>({...}) instead of std::array
std::array<Box<Point>, 2> boxed{Box<Point>{{1, 2}}, Box<Point>{{3, 4}}};

template <class T> auto unknown()
{
  std::array<Box<T>, 1> dependent{Box<T>{}};
  return dependent;
}

auto instantiated = unknown<Point>();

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

// The second element reads the first through a reference to an earlier declaration.
extern const std::array<Point, 2> path;
constexpr auto& pathAlias = path;
constexpr std::array<Point, 2> path{Point{7, 0}, Point{pathAlias[0].x + 1, 0}};
static_assert(path[1].x == 8);

extern const std::array<Rect, 2> rectangles;
constexpr auto& original = rectangles;
constexpr auto& rectAlias{original};
constexpr std::array<Rect, 2> rectangles{Rect{{7, 0}, {}}, rectAlias[0]};
static_assert(rectangles[1].first.x == 7);
// warn: use std::to_array<T>({...}) instead of std::array
constexpr std::array<Rect, 2> otherRectangles{Rect{{8, 0}, {}}, rectAlias[0]};
static_assert(otherRectangles[1].first.x == 7);

extern const std::array<int, 2> steps;
constexpr auto stepPointer = &steps;
constexpr std::array<int, 2> steps{41, (*stepPointer)[0] + 1};
static_assert(steps[1] == 42);
// warn: use std::to_array<T>
constexpr std::array<int, 2> otherSteps{17, (*stepPointer)[0] + 1};
static_assert(otherSteps[1] == 42);

extern const std::array<int, 2> counts;
auto* const countsPointer{&counts};
const std::array<int, 2> counts{1, (*countsPointer)[0]};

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
