// SPDX-License-Identifier: MIT

#include <any>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <random>
#include <source_location>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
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

template <class T> struct InheritedValues : Values<T>
{
  using Values<T>::Values;
  InheritedValues() : Values<T>{} {}
};
// No instantiation is needed to see that the inherited constructor set is unresolved.
template <class T> struct UsesInherited
{
  InheritedValues<T> member;
  UsesInherited(T value) : member(value) {}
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
        // The parameter of Coordinate<T> has the type T, but size_t can be wider.
        extent(n),
        // T can be wider than the parameter of Point.
        point(value)
  {
  }
  std::vector<T> data;
  Storage fill;
  Values<T> values;
  Choice choice;
  Coordinate<T> coordinate;
  Coordinate<T> extent;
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

int mark(int);
int change(int&);
int combine(int, int);
struct Reading
{
  operator int() const;
};
struct WithDefault
{
  WithDefault(int, int = 2, int = mark(3));
};
struct LiteralDefault
{
  LiteralDefault(int, int, int = 3);
};
void argumentOrder(int& value, int other, Reading reading, volatile int& first, volatile int& second)
{
  Segment calls(mark(1), mark(2));
  auto changed = Segment(value, change(value));
  delete new Segment(reading, value);
  Segment samples(first, second);
  Segment ordered{mark(1), mark(2)};
  // warn: use brace initialization 'single{...}'
  Segment single(mark(1), 2);
  // warn: use brace initialization 'nested{...}'
  Point nested(combine(mark(1), mark(2)));
  // warn: use brace initialization 'elided{...}'
  Segment elided(
    Segment(mark(1), mark(2)));
  WithDefault reads(value, other);
  WithDefault callsWithDefault(mark(1));
  // warn: use brace initialization 'plain{...}'
  LiteralDefault plain(value, other);
}

template <class> struct DefaultMarks { DefaultMarks(int = mark(1), int = mark(2)); };
template <class T> struct OrderedMembers
{
  DefaultMarks<T> hidden;
  Segment calls;
  Segment reads;
  OrderedMembers(int x, int y)
    : hidden(), calls(mark(1), mark(2))
    // warn: use brace initialization 'reads{...}'
    , reads(x, y)
  {
  }
};

template <class... Args> struct PackedMarks
{
  struct Target { Target(Args...); } target;
  PackedMarks(Args... args) : target(args...) {}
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
  // Parenthesized aggregate initialization already evaluates left to right.
  // warn: use brace initialization 'ordered{...}'
  Pixel ordered(mark(1), mark(2));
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

// Braces create a temporary for a reference member unless the initializer already refers to such an object.
struct Aggregate
{
  int value;
};
struct AggregateSource
{
  Aggregate aggregate;
  operator Aggregate const&() const { return aggregate; }
  explicit operator int const&() const { return aggregate.value; }
};
struct DerivedAggregate : Aggregate
{
};
struct References
{
  Aggregate const& converted;
  Aggregate const& same;
  Aggregate const& base;
  int const& number;
  References(AggregateSource const& source, Aggregate const& aggregate, DerivedAggregate& derived)
    : converted(source)
    // warn: use brace initialization 'same{...}'
    , same(aggregate)
    // warn: use brace initialization 'base{...}'
    , base(derived)
    , number(source)
  {
  }
};

// Aggregate initialization would use the private members of Secret from here.
class Secret
{
  Secret() = default;
  friend struct Friendly;
};
class Buried
{
  ~Buried() = default;
  friend struct Undertaker;
};
struct Friendly
{
  Secret secret;
};
struct Undertaker
{
  Buried buried;
  int count = 0;
};
void friends()
{
  auto friendly = Friendly();
  auto undertaker = Undertaker();
}

// An instantiation shows which initializers braces would break.
template <class T> struct Cell
{
  T value;
  // warn: use brace initialization 'value{...}'
  Cell() : value() {}
};
template <class T> struct Slot
{
  struct Inner
  {
    T value;
    Inner() : value() {}
  };
  T value;
  T other;
  Slot() : value() {}
  // warn: use brace initialization 'other{...}'
  explicit Slot(int) : value{}, other() {}
};
Cell<Point*> cell;
Slot<Counter> slot;
Slot<Counter>::Inner inner;

// A dependent argument can initialize the first member of an aggregate, and narrow for it.
template <class T> struct Simple
{
  T value;
};
template <class T> struct Holder
{
  Simple<T> simple;
  Simple<T> copy;
  Coordinate<T> member;
  Coordinate<typename T::size_type> dependent;
  template <class U>
  Holder(U input, Simple<T> const& other, typename T::size_type size)
    : simple(input)
    // warn: use brace initialization 'copy{...}'
    , copy(other)
    , member(input)
    // warn: use brace initialization 'dependent{...}'
    , dependent(size)
  {
  }
};

// An inherited constructor narrows its argument, too.
struct Shortened
{
  Shortened(short value);
};
template <class T> struct Inheriting : Shortened
{
  using Shortened::Shortened;
};
template <class T> struct InheritingHolder
{
  Inheriting<T> item;
  explicit InheritingHolder(int count) : item(count) {}
};
InheritingHolder<int> inheriting{42};

// Parentheses clear the whole object first. With braces, a constructor that leaves a member unset stays noticeable.
struct Unset
{
  int value;
  constexpr Unset() {}
};
struct Cleared
{
  Unset member;
};
struct ClearedBase : Unset
{
};
struct ClearedArray
{
  Unset members[2];
};
struct ClearedDefault
{
  // warn: use brace initialization 'Unset{...}'
  Unset member = Unset();
  int count = 1;
};
class ClearedPrivate
{
  Unset _member;
};
struct Titled
{
  std::string title;
  std::vector<Unset> members;
  int count;
};
// Also a function or a class of the library can leave such a member unset.
constexpr Unset makeUnset()
{
  return Unset{};
}
struct Produced
{
  Unset member = makeUnset();
};
struct Paired
{
  std::pair<Unset, int> members;
};
struct Tupled
{
  std::tuple<int, std::array<Unset, 2>> members;
};
struct Varied
{
  std::variant<int, Unset> member{std::in_place_index<1>};
};
struct Placed
{
  std::optional<Unset> member{std::in_place};
};
struct Chosen
{
  Unset member = sizeof(int) == 4 ? makeUnset() : Unset{};
};
struct Numbered
{
  int value;
  constexpr Numbered(int) {}
};
struct Renumbered : Numbered
{
  using Numbered::Numbered;
};
struct Forwarding
{
  Renumbered member{1};
};
struct Known
{
  int value;
};
std::string makeTitle();
struct Filled
{
  std::string title = makeTitle();
  std::pair<Known, int> known;
  std::optional<Unset> empty;
  std::unique_ptr<Unset> pointer;
  std::array<Known, 2> list{};
  Known copied = Known{1};
  int number = 1;
  int const& reference = number;
  int numbers[4];
  std::function<void()> action = [this] { number = 2; };
};
struct Clearing
{
  Cleared member;
  Unset direct;
  Unset members[2];
  Cleared nested[2];
  Clearing()
    : member()
    // warn: use brace initialization 'direct{...}'
    , direct()
    // warn: use brace initialization 'members{...}'
    , members()
    , nested()
  {
  }
};
static_assert(__builtin_constant_p(Cleared().member.value) && !__builtin_constant_p(Cleared{}.member.value));
static_assert(__builtin_constant_p(Produced().member.value) && !__builtin_constant_p(Produced{}.member.value));
static_assert(__builtin_constant_p(Chosen().member.value) && !__builtin_constant_p(Chosen{}.member.value));
static_assert(__builtin_constant_p(Forwarding().member.value) && !__builtin_constant_p(Forwarding{}.member.value));
static_assert(__builtin_constant_p(Paired().members.first.value));
static_assert(!__builtin_constant_p(Paired{}.members.first.value));
static_assert(__builtin_constant_p(ClearedBase().value) && !__builtin_constant_p(ClearedBase{}.value));
static_assert(__builtin_constant_p(ClearedArray().members[1].value));
static_assert(!__builtin_constant_p(ClearedArray{}.members[1].value));
static_assert(__builtin_constant_p(ClearedDefault().member.value));
static_assert(!__builtin_constant_p(ClearedDefault{}.member.value));
void clearing()
{
  auto cleared = Cleared();
  auto base = ClearedBase();
  auto array = ClearedArray();
  auto defaulted = ClearedDefault();
  auto produced = Produced();
  auto paired = Paired();
  auto tupled = Tupled();
  auto varied = Varied();
  auto placed = Placed();
  auto chosen = Chosen();
  auto forwarding = Forwarding();
  // warn: use brace initialization 'Filled{...}'
  auto filled = Filled();
  delete new Cleared();
  // Its own constructor runs either way.
  // warn: use brace initialization 'Unset{...}'
  auto unset = Unset();
  // Braces clear a class with private members too.
  // warn: use brace initialization 'ClearedPrivate{...}'
  auto hidden = ClearedPrivate();
  // The standard library leaves no member unset that a program could read.
  // warn: use brace initialization 'Titled{...}'
  auto titled = Titled();
  // warn: use brace initialization 'Titled{...}'
  delete new Titled();
}

// The implicit constructor and the aggregate use the same default at different locations.
struct Located
{
  std::source_location where = std::source_location::current();
};
constexpr auto constructed = Located(), aggregated = Located{};
static_assert(constructed.where.line() != aggregated.where.line());

constexpr unsigned lineNumber(unsigned line = __builtin_LINE()) { return line; }
struct InferredLine { unsigned line = lineNumber(); };
struct FixedLine { unsigned line = lineNumber(2); };
constexpr auto inferred = InferredLine(), listed = InferredLine{};
static_assert(inferred.line != listed.line);
// warn: use brace initialization 'FixedLine{...}'
constexpr auto fixed = FixedLine();

// In a template, Clang keeps only the arguments of an initializer that does not depend on a parameter.
template <class T> struct Independent : Extent
{
  Point origin;
  Label label;
  Cleared cleared;
  std::vector<int> count;
  std::vector<int> copy;
  Extent narrowed;
  Aggregate aggregate;
  T value;
  explicit Independent(long size, std::vector<int> const& other, AggregateSource const& source)
    // warn: use brace initialization 'Extent{...}'
    : Extent(4)
    // warn: use brace initialization 'origin{...}'
    , origin(1)
    // warn: use brace initialization 'label{...}'
    , label(text())
    , cleared()
    , count(3)
    // warn: use brace initialization 'copy{...}'
    , copy(other)
    , narrowed(size)
    , aggregate(source)
    , value{}
  {
  }
};
template struct Independent<int>;
template <class T> struct NeverUsed : Extent
{
  Point origin;
  Extent narrowed;
  // warn: use brace initialization 'Extent{...}'
  explicit NeverUsed(long size) : Extent(4)
    // warn: use brace initialization 'origin{...}'
    , origin(1)
    , narrowed(size)
  {
  }
};

// The argument can itself be a conversion or a template argument.
template <int N> struct Sized : Point
{
  // warn: use brace initialization 'Point{...}'
  Sized() : Point(N) {}
};
template struct Sized<1>;
struct Converting
{
  operator std::vector<int>() const;
};
struct Kept
{
  explicit Kept(int);
  ~Kept() = delete;
};
void convertingArguments(Converting const& source)
{
  // warn: use brace initialization 'Kept{...}'
  auto* kept = new Kept(1);
  // warn: use brace initialization 'label{...}'
  Label label(std::string{"name"});
  // warn: use brace initialization 'std::vector<int>{...}'
  auto converted = std::vector<int>(source);
}

// Clang gives up on the program when it considers the list constructor.
template <class T> struct Rejected
{
  static_assert(sizeof(T) == 0);
  Rejected(int);
};
struct Rejecting
{
  Rejecting(int);
  Rejecting(std::initializer_list<Rejected<int>>);
};
void rejecting()
{
  Rejecting rejecting(1);
}

// Braces can deduce another type.
template <class T> struct Deduced
{
  constexpr Deduced(int) {}
  constexpr Deduced(int, int) {}
  constexpr Deduced(T const*) {}
};
Deduced(int) -> Deduced<int>;
Deduced(int, int) -> Deduced<int>;
Deduced(std::initializer_list<int>) -> Deduced<char>;
// With braces, two guides can also be equally good.
template <class T> struct Undecided
{
  constexpr Undecided(T) {}
};
Undecided(std::initializer_list<int>) -> Undecided<char>;
Undecided(std::initializer_list<long>) -> Undecided<char>;
Undecided undecided(1U);
static_assert(std::is_same_v<decltype(Deduced(1)), Deduced<int>>);
static_assert(std::is_same_v<decltype(Deduced{1}), Deduced<char>>);
static_assert(std::is_same_v<decltype(Deduced{1, 2}), Deduced<char>>);
void deduction(double const* number)
{
  Deduced one(1);
  Deduced two(1, 2);
  auto temporary = Deduced(1);
  auto object = Deduced(1, 2);
  delete new Deduced(1);
  // warn: use brace initialization 'pointer{...}'
  Deduced pointer(number);
  // warn: use brace initialization 'fixed{...}'
  Deduced<int> fixed(1);
}

// In a template, Clang does not analyze T(x) yet if the value of x depends on a parameter.
struct Handle
{
  explicit Handle(std::size_t size);
  explicit Handle(char const* text, void const* owner);
};
struct Taking
{
  Taking(Handle handle);
  Taking(Handle handle, int priority);
};
struct Shrinking
{
  explicit Shrinking(int size);
};
template <class T> struct ValueOnly
{
  Taking owner() const
  {
    // warn: use brace initialization 'Taking{...}'
    return Taking(Handle{"x", this});
  }
  // warn: use brace initialization 'Handle{...}'
  Handle size() const { return Handle(sizeof(T)); }
  // warn: use brace initialization 'Handle{...}'
  Handle widened() const { return Handle(std::uint32_t{sizeof(T) % 8}); }
  // The size might not fit.
  Shrinking shrinking() const { return Shrinking(sizeof(T)); }
};

// GCC also rejects a narrowing conversion on the way to a class.
struct FromInteger
{
  FromInteger(int value);
};
struct Wrapping
{
  Wrapping(FromInteger value, int priority = 1.5);
};
void narrowingOnTheWay(double number, int count)
{
  Wrapping constant(1.5);
  Wrapping variable(number);
  // warn: use brace initialization 'exact{...}'
  Wrapping exact(count);
}

// The object is the temporary itself, not a copy, but the parentheses belong to the variable.
struct Elided
{
  constexpr Elided(int, int) {}
};
struct Generic
{
  Generic() = default;
  template <class T> constexpr Generic(T) : selected{1} {}
  constexpr Generic(std::initializer_list<Generic>) : selected{2} {}
  int selected = 0;
};
// Braces would put the object into a list.
static_assert(Generic(Generic{}).selected == 0 && Generic{Generic{}}.selected == 2);
struct Members
{
  Members()
    // warn: use brace initialization 'first{...}'
    : first(
        // warn: use brace initialization 'Elided{...}'
        Elided(1, 2))
    , second(Generic{})
  {
  }
  Elided first;
  Generic second;
};

// Clang replaces such a call by a trap, and declares that function when it first needs it.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnon-pod-varargs"
struct Variadic
{
  Variadic(...);
};
void variadic(std::string const& object)
{
  Variadic first(object);
  auto second = Variadic(1, object);
  // warn: use brace initialization 'Variadic{...}'
  auto third = Variadic(1, 2);
}
#pragma clang diagnostic pop

// An implicit copy also uses the copy constructors of the members, which can leave something unset.
struct Leaf
{
  int value;
  constexpr Leaf() : value{42} {}
  constexpr Leaf(Leaf const&) {}
};
struct Grown
{
  int value = 42;
  constexpr Grown() = default;
  template<class Other>
  constexpr Grown(Other&&)
  {
  }
  constexpr ~Grown() {}
};
struct Copied
{
  int value = 42;
};
template<class Member> struct Boxed
{
  Member leaf;
};
constexpr Boxed<Leaf> leafSource{};
constexpr Boxed<Leaf[2]> elementsSource{};
constexpr std::pair<Leaf, int> pairSource{};
constexpr Boxed<Copied> copiedSource{};
struct CopiesLeaf
{
  Boxed<Leaf> copy = leafSource;
};
struct CopiesElements
{
  Boxed<Leaf[2]> copy = elementsSource;
};
struct CopiesPair
{
  std::pair<Leaf, int> copy = pairSource;
};
auto const capture = [leaf = leafSource] {};
struct CopiesCapture
{
  std::remove_const_t<decltype(capture)> copy = capture;
};
Boxed<Grown> grownSource{};
struct MovesGrown
{
  Boxed<Grown> copy = std::move(grownSource);
};
struct CopiesGrown
{
  Boxed<Grown> copy = grownSource;
};
struct CopiesAll
{
  Boxed<Copied> copy = copiedSource;
};
constexpr bool copiesLeaf()
{
  auto cleared = CopiesLeaf();
  return cleared.copy.leaf.value == 0;
}
static_assert(copiesLeaf());
static_assert(__builtin_constant_p(CopiesLeaf().copy.leaf.value));
static_assert(!__builtin_constant_p(CopiesLeaf{}.copy.leaf.value));
void copies()
{
  auto elements = CopiesElements();
  auto pair = CopiesPair();
  auto closure = CopiesCapture();
  auto grown = MovesGrown();
  // warn: use brace initialization 'CopiesGrown{...}' instead of parentheses
  auto trivial = CopiesGrown();
  // warn: use brace initialization 'CopiesAll{...}' instead of parentheses
  auto all = CopiesAll();
}
