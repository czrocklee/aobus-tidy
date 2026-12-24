// SPDX-License-Identifier: MIT

#include <initializer_list>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

using View = std::string_view;
void work()
{
  // warn: primitive type should use an explicit type instead of auto
  auto value = 1;
  // warn: primitive type should use assignment-style initialization
  int count{1};
  int size = 2;
  // warn: prefer standard literals 'auto label = "..."sv'
  View label{"test"};
  auto other = View{"ok"};
}

template <typename T> void make()
{
  auto value = T{1};
  T count{2};
}

template void make<int>();

template <typename T> struct Settings
{
  // warn: primitive type should use an explicit type instead of auto
  static constexpr auto count = 1;
};

static_assert(Settings<int>::count == Settings<long>::count);

enum class Mode
{
  First,
  Last
};

void modes(Mode (&values)[2])
{
  Mode first{Mode::First}, last{Mode::Last};
  // warn: redundant initialization from a same-type enumerator
  Mode chosen{Mode::First};
  for (Mode entry : values)
    chosen = entry;
  auto action = [limit = 3] { return limit; };
  // warn: redundant initialization from a same-type enumerator
  auto repeated = Mode(Mode::First);
  // warn: for a braced enum local, prefer auto
  Mode copy{chosen};
  volatile Mode flag{Mode::First};
  // warn: for a braced enum local, prefer auto
  Mode raw{0};
  auto named = Mode{0};
  Mode direct = Mode::First;
  auto selected = Mode::Last;
}

static Mode initial{Mode::First};

namespace third_party
{
  template <class T> struct vector
  {
    vector(int, T);
    vector(std::initializer_list<T>);
  };
} // namespace third_party

struct Bag
{
  using Values = std::initializer_list<int>;
  constexpr Bag(int count, int value) : size(count), first(value) {}
  constexpr Bag(Values const& values, bool = false) : size(values.size()), first(*values.begin()) {}
  std::size_t size;
  int first;
};
static_assert(Bag(3, 4).size == 3 && Bag(3, 4).first == 4);
static_assert(Bag{3, 4}.size == 2 && Bag{3, 4}.first == 3);

struct InheritedBag : Bag
{
  using Bag::Bag;
};

struct GenericBag
{
  GenericBag(int, int);
  template <class T> GenericBag(std::initializer_list<T>);
};

struct Pair
{
  Pair(int, int);
  Pair(std::initializer_list<int>, int);
};

void construct()
{
  // warn: auto filled = Type(...)
  third_party::vector<int> filled(3, 4);
  // warn: auto bag = Type(...)
  Bag bag(3, 4);
  // warn: auto inherited = Type(...)
  InheritedBag inherited(3, 4);
  // warn: auto listed = Type{...}
  Bag listed{3, 4};
  // warn: auto generic = Type(...)
  GenericBag generic(3, 4);
  // warn: auto pair = Type{...}
  Pair pair(3, 4);
  // warn: auto standard = Type(...)
  std::vector<int> standard(3, 4);
  // warn: auto text = Type(...)
  std::string text(3, 'x');
  // warn: prefer standard literals
  std::string literal("message");
  // warn: auto counted = Type(...)
  std::string counted("message", 3);
  // warn: auto terminated = Type(...)
  std::string terminated("a\0b");
  // warn: auto wide = Type{...}
  std::u16string_view wide(u"a\0b");
  // warn: auto prefix = Type{...}
  std::string_view prefix("abc", 2);
  struct Traits : std::char_traits<char>
  {
  };
  // warn: auto custom = Type{...}
  std::basic_string_view<char, Traits> custom("message");
  auto preserved = Bag(3, 4);
}

template <class T> void initialize(T value)
{
  using Sequence = third_party::vector<T>;
  // warn: auto many = Type(...)
  Sequence many(3, value);
  // warn: auto some = Type{...}
  Sequence some{value};
  // warn: primitive type should use an explicit type instead of auto
  auto fixed = int(value);
  auto deduced = T(value);
  auto converted = static_cast<int>(value);
  auto product = int(value) * 2;
}
template void initialize<int>(int);
template void initialize<short>(short);

// warn: primitive type should use assignment-style initialization
static int total{0};
// warn: primitive type should use an explicit type instead of auto
constexpr auto limit = -1;
static Bag stored(3, 4);

#define DECLARE_VALUE(name) int name{1}
void scopes(int* data)
{
  DECLARE_VALUE(macro);
  auto pointer = data;
  static int count = 1;
  // warn: primitive type should use assignment-style initialization
  static int offset(2);
  // warn: primitive type should use an explicit type instead of auto
  auto enabled{true};
  auto computed = count + offset;
  auto cast = static_cast<unsigned>(1);
}

struct ExplicitInteger
{
  explicit constexpr operator int() const { return 3; }
};

void conversions(int input)
{
  using ConstInteger = int const;
  using VolatileInteger = int volatile;
  // warn: primitive type should use an explicit type instead of auto
  auto first = ConstInteger{input};
  // warn: primitive type should use an explicit type instead of auto
  auto second = VolatileInteger(input);
  static_assert(std::is_same_v<decltype(first), int>);
  static_assert(std::is_same_v<decltype(second), int>);
  ++first;
  ++second;
  auto source = ExplicitInteger{};
  // warn: primitive type should use an explicit type instead of auto
  auto converted = int{source};
  // warn: primitive type should use an explicit type instead of auto
  auto functional{int(input)};
  // warn: primitive type should use an explicit type instead of auto
  auto unary = +('x');
  // warn: primitive type should use an explicit type instead of auto
  auto number{0.25F};
  auto direct{static_cast<int>(source)};
  auto compound{int(input) * 2};
}

// warn: primitive type should use an explicit type instead of auto
thread_local auto last = 1;

template <class T> struct Partial;
template <class T> struct Partial<T*>
{
  // warn: primitive type should use an explicit type instead of auto
  static constexpr auto fixed = 2;
  static constexpr auto dependent = T{2};
};
static_assert(Partial<int*>::fixed == Partial<short*>::dependent);

void generic()
{
  auto select = []<class T>(T input)
  {
    // warn: primitive type should use an explicit type instead of auto
    auto index = 1;
    auto entry = T{1};
    return index + entry + input;
  };
  // warn: primitive type should use an explicit type instead of auto
  thread_local auto count = 1;
  auto selected = select(0) + select(1.0);
}

template <class T> struct Resource
{
  Resource(T*);
};
template <class T> void pointers(T* ptr)
{
  Resource<T> empty(nullptr);
  Resource<T> alsoEmpty{nullptr};
  // warn: auto full = Type{...}
  Resource<T> full(ptr);
  T* copy = ptr;
}
template void pointers<int>(int*);
