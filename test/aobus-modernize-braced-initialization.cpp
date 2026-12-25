// SPDX-License-Identifier: MIT

#include <any>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <utility>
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
struct Result
{
  constexpr Result() = default;
  constexpr Result(std::initializer_list<int>) : listed{true} {}
  bool listed = false;
};
struct Source
{
  constexpr operator int() const { return 1; }
  constexpr operator Result() const { return Result{}; }
};
constexpr Source source;
static_assert(!Result(source).listed && Result{source}.listed);
struct Owner
{
  Owner(Source value) : result(value) {}
  Result result;
};

struct Label { Label(std::string); };
std::string text();
void cleanup()
{
  // warn: use brace initialization 'label{...}'
  Label label(text());
}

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

struct Delegating
{
  Delegating(int);
  // warn: use brace initialization 'Delegating{...}'
  Delegating() : Delegating(1) {}
};

template <class T> struct Values
{
  Values(int);
  Values(std::initializer_list<T>);
};

template <class T> struct Coordinate
{
  explicit Coordinate(T);
};

template <class T> struct Buffer : Values<T>
{
  using Storage = std::vector<T>;
  Buffer(std::size_t n, T value)
      : Values<T>(1),
        data(n),
        fill(n, value),
        values(2),
        choice(value),
        // warn: use brace initialization 'coordinate{...}'
        coordinate(value),
        // T can be wider than the parameter of Point.
        point(value)
  {
  }
  std::vector<T> data;
  Storage fill;
  Values<T> values;
  Choice choice;
  Coordinate<T> coordinate;
  Point point;
};

template <class T> struct Empty
{
  // warn: use brace initialization 'value{...}'
  Empty() : value(), entries() {}
  T value;
  std::vector<T> entries;
};

template <class T> struct Wrapper
{
  Wrapper(int n) : value(n) {}
  T value;
};

template struct Wrapper<Point>;
template struct Wrapper<std::vector<int>>;

struct Segment
{
  Segment(int);
  Segment(int, int);
};

template <class T> T make(int count, int value)
{
  T local(count, value);
  auto single = T(count);
  delete new T(count, value);
  // warn: use brace initialization 'fixed{...}'
  Segment fixed(count, value);
  // warn: use brace initialization
  auto cast = Segment(count);
  // warn: use brace initialization
  auto literal = Segment(4);
  // warn: use brace initialization
  delete new Segment(count, value);
  // warn: use brace initialization
  auto temporary = Segment(count, value);
  return T(count, value);
}

template Segment make<Segment>(int, int);
template std::vector<int> make<std::vector<int>>(int, int);

struct Numbers : std::vector<int>
{
  operator int() const { return 7; }
};

Numbers numbers();
void derivedCopy(Numbers const& input)
{
  std::vector<int> copy(input);
  std::vector<int> moved(numbers());
  // warn: use brace initialization 'plainMove{...}'
  std::vector<int> plainMove(std::move(copy));
}

struct Group
{
  Group(std::vector<Group> const&);
};

void copies(std::vector<std::any> const& source, std::vector<int> const& numbers,
            std::vector<Point> const& points, std::vector<std::string> const& names)
{
  // Braces store the entire source vector in one std::any instead of copying its elements.
  std::vector<std::any> copy(source);
  auto temporary = std::vector<std::any>(source);
  delete new std::vector<std::any>(source);
  std::vector<std::any> moved(std::move(copy));
  std::vector<Group> groups;
  std::vector<Group> nested(groups);
  // warn: use brace initialization 'plain{...}'
  std::vector<int> plain(numbers);
  // warn: use brace initialization 'coordinates{...}'
  std::vector<Point> coordinates(points);
  // warn: use brace initialization 'labels{...}'
  std::vector<std::string> labels(names);
}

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

struct Description
{
  std::string name;
  std::string text;
};

// A braced list becomes one element: the two literals would be an iterator pair.
struct Names
{
  Names() : names({"a", "b"}), rows({{"fake", "desc"}}) {}
  std::vector<std::string> names;
  std::vector<Description> rows;
};
void bracedLists()
{
  std::vector<std::string> names({"a", "bcd"});
  Description single({"a", "bcd"});
  auto temporary = std::vector<std::string>({"a", "bcd"});
}

struct Text
{
  operator char const*() const;
  operator bool() const;
};
struct AnyHolder
{
  std::any value;
};
struct AnySource
{
  operator AnyHolder() const;
};

void convertedArguments(std::initializer_list<std::any> list,
                        std::initializer_list<int> numbers,
                        std::allocator<std::any> const& allocator,
                        Text const& text,
                        AnySource const& source)
{
  // Each argument can itself become an element or a member.
  auto listed = std::vector<std::any>(list);
  auto allocated = std::vector<std::any>(allocator);
  auto deduced = std::vector(numbers);
  static_assert(!std::is_same_v<decltype(deduced), decltype(std::vector{numbers})>);
  auto converted = std::string(text);
  auto held = AnyHolder(source);
}

struct Pinned
{
protected:
  Pinned() = default;
  ~Pinned() = default;
};
struct Counter : Pinned
{
  int count = 0;
};
// Aggregate initialization would call the protected members from here.
void aggregateBase() { auto counter = Counter(); }

void narrowed(std::vector<int> const& values, char const* text, int length, int seed)
{
  std::uniform_int_distribution<int> distribution(0, values.size() - 1);
  std::mt19937 engine(seed);
  std::string_view view(text, length);
  auto temporary = std::string_view(text, length);
  // A constant that fits is not a narrowing conversion.
  // warn: use brace initialization 'prefix{...}'
  std::string_view prefix(text, 3);
}

int compute(std::initializer_list<int>);
void discard(bool ready)
{
  ready ? void(compute({1})) : void(compute({2}));
}

void categories(Point&& moved)
{
  // decltype(moved) is a reference, which braces cannot bind to an lvalue.
  auto other = decltype(moved)(moved);
}

struct Pixel
{
  int x, y;
};
void nestedLists()
{
  // warn: use brace initialization
  auto point = Point(compute({1, 2}));
#if __cplusplus >= 202002L
  // warn: use brace initialization 'pixel{...}'
  Pixel pixel(1, 2);
  // warn: use brace initialization
  auto other = Pixel(1, 2);
#endif
}

// warn: use brace initialization 'greeting{...}'
std::string greeting("literal");
void statics()
{
  // warn: use brace initialization 'label{...}'
  static std::string label("literal");
}

// Only the definition has an initializer to change.
extern Point const shared;
// warn: use brace initialization 'shared{...}'
Point const shared(1);
struct Units
{
  static std::string const kName;
};
// warn: use brace initialization 'kName{...}'
std::string const Units::kName("unit");
template <class T> struct Unit
{
  static char const value[];
};
template <> char const Unit<int>::value[];
template <> char const Unit<int>::value[] = "i";

// Braces would reject an argument that converts to a narrower type. In a template, its type is unknown.
struct Extent
{
  Extent(unsigned count, void const* data = nullptr);
};
struct Tagged
{
  template <class T> Tagged(T tag, short id);
};
template <class T> struct View : Extent
{
  T const* first;
  unsigned long length;
  unsigned long fixed;
  Extent extent;
  Tagged tagged;
  T value;

  View(T const* begin, T const* end, unsigned long size)
    : Extent(end - begin)
    , first{begin}
    , length(end - begin)
    // warn: use brace initialization 'fixed{...}' instead of parentheses
    , fixed(size)
    , extent(sizeof(T), begin)
    , tagged(begin, end - begin)
    , value(*begin)
  {
  }
};
template <class T> struct Named : Extent
{
  Extent extent;
  // warn: use brace initialization 'Extent{...}' instead of parentheses
  Named(T const* begin, unsigned size) : Extent(size, begin)
    // warn: use brace initialization 'extent{...}' instead of parentheses
    , extent(2, begin)
  {
  }
};
template <class T> void measure(T const* begin, T const* end)
{
  Extent extent(end - begin);
  auto* owned = new Extent(end - begin);
}
template <class T> concept Narrow = requires(T value) { Extent{value}; };
static_assert(!Narrow<long> && Narrow<unsigned>);
template struct View<int>;
template struct Named<int>;
template void measure(int const*, int const*);

// Zero is also a null pointer.
struct Zero
{
  constexpr Zero(double) : selected{1} {}
  constexpr Zero(std::initializer_list<char const*>) : selected{2} {}
  int selected;
};
struct Caption
{
  Caption(char const*);
};
struct Captions
{
  Captions(double);
  Captions(std::initializer_list<Caption>);
};
static_assert(Zero(0).selected == 1 && Zero{0}.selected == 2);
void zeros(double value)
{
  Zero zero(0);
  Zero null(0L);
  Captions texts(0);
  // warn: use brace initialization 'exact{...}' instead of parentheses
  Zero exact(value);
  // warn: use brace initialization 'one{...}' instead of parentheses
  Zero one(1.0);
}

// A temporary lives as long as the aggregate only if braces bind it to a reference member.
struct Token
{
  int* destroyed;
  constexpr ~Token()
  {
    if (destroyed != nullptr)
    {
      ++*destroyed;
    }
  }
  int id = 0;
};
constexpr Token none{nullptr};
struct Reference
{
  Token const& token = none;
};
struct Nested
{
  Reference reference;
};
struct Member
{
  int const& id;
};
struct TokenOwner
{
  Token token;
};
constexpr int countBraced()
{
  int destroyed = 0;
  Reference value{Token{&destroyed}};
  return destroyed;
}
constexpr int countParenthesized()
{
  int destroyed = 0;
  Reference value(Token{&destroyed});
  return destroyed;
}
static_assert(countBraced() == 0 && countParenthesized() == 1);
void temporaries(Token& token)
{
  Reference bound(Token{nullptr});
  Nested nested(Reference{Token{nullptr}});
  Member member(Token{nullptr}.id);
  // warn: use brace initialization 'lasting{...}' instead of parentheses
  Reference lasting(token);
  // warn: use brace initialization 'owner{...}' instead of parentheses
  TokenOwner owner(Token{nullptr});
}
