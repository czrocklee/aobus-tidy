// SPDX-License-Identifier: MIT

#include <array>
#include <bitset>
#include <cstddef>
#include <initializer_list>
#include <random>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

using View = std::string_view;
void work()
{
  // warn at value: primitive type should use an explicit type instead of auto
  auto value = 1;
  // warn: primitive type should use assignment-style initialization
  int count{1};
  int size = 2;
  // warn at label: prefer standard literals 'auto label = "..."sv'
  View label{"test"};
  auto other = View{"ok"};
}

struct Error
{
  int code;
};

void exceptions()
{
  using Table = int[3];
  char buffer[16];
  Table table{1, 2, 3};
  Error errors[2]{};
  try
  {
    throw Error{1};
  }
  catch (Error error)
  {
    // warn: auto local = Type{...}
    Error local{error.code};
  }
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

struct Numbers : std::vector<int>
{
  operator int() const { return 7; }
};

Numbers numbers();
void construct()
{
  // warn: auto moved = Type(...)
  std::vector<int> moved(numbers());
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
  // warn: auto terminated = Type{...}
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
  // warn: assignment-style initialization 'Type raw = ...'
  int* raw(data);
  // warn: assignment-style initialization 'Type ref = ...'
  int& ref(*data);
  // warn: assignment-style initialization 'Type empty = ...'
  std::nullptr_t empty(nullptr);
  int* assigned = raw;
  int& alias = ref;
  std::nullptr_t null = nullptr;
  static int count = 1;
  // warn: primitive type should use assignment-style initialization
  static int offset(2);
  // warn: primitive type should use an explicit type instead of auto
  auto enabled{true};
  auto computed = count + offset;
  auto cast = static_cast<unsigned>(1);
}

struct Handle
{
  int value = 7;
  constexpr explicit operator int*() { return &value; }
  constexpr operator std::nullptr_t() const { return nullptr; }
  explicit operator int&();
};

constexpr bool selectsPointer(Handle handle)
{
  int* direct(handle);
  int* assigned = handle;
  return direct == &handle.value && assigned == nullptr;
}
static_assert(selectsPointer({}));

template <class T> constexpr bool dependentPointer(T handle)
{
  int* direct(handle);
  int* listed{handle};
  // warn: assignment-style initialization 'Type copy = ...'
  int* copy(direct);
  return copy == &handle.value && listed == copy;
}
static_assert(dependentPointer(Handle{}));

struct Null
{
  explicit operator std::nullptr_t() const;
};

void directConversions(Handle handle, Null none)
{
  int* pointer{handle};
  int& reference(handle);
  std::nullptr_t empty(none);
  // warn: assignment-style initialization 'Type cast = ...'
  int* cast(static_cast<int*>(handle));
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

struct Competing
{
  int selected;
  constexpr explicit Competing(int) : selected(1) {}
  constexpr Competing(long) : selected(2) {}
};
constexpr bool keepsConversion()
{
  // Braces would also consider the explicit constructor.
  Competing implicit = 1;
  return implicit.selected == 2 && Competing{1}.selected == 1;
}
static_assert(keepsConversion());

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

void narrowing(std::vector<int> const& values, char const* text, int length, int seed)
{
  Counter counter;
  // Braces reject these conversions.
  // warn: auto distribution = Type(...)
  std::uniform_int_distribution<int> distribution(0, values.size() - 1);
  // warn: auto engine = Type(...)
  std::mt19937 engine(seed);
  // warn: auto view = Type(...)
  std::string_view view(text, length);
  // warn: auto bits = Type(...)
  std::bitset<8> bits(seed);
}

struct Status
{
  int code;
};
int Status(int);
void unwritable()
{
  // The function hides the class, and an unnamed class has no name to write.
  struct Status status{};
  struct
  {
    int low, high;
  } limits{1, 2};
  // warn: assignment-style initialization 'Type member = ...'
  int Error::* member{&Error::code};
}

#define VERSION "1.2"
void literalMacros()
{
  // A suffix cannot be appended to a macro name.
  // warn: auto file = Type{...}
  std::string file(__FILE__);
  // warn: auto version = Type{...}
  std::string version(VERSION);
}

void explicitDirect()
{
  Competing const& bound{1};
  bool empty(nullptr);
}

void uninitialized()
{
  // An empty initializer would clear the storage.
  std::array<std::byte, 4096> buffer;
  Error error;
  // warn: auto names = Type{...}
  std::vector<std::string> names;
}

void groups()
{
  Bag first(3, 4), last(5, 6);
  for (std::vector<int>::const_iterator it{}, end{}; it != end; ++it) {}
}

struct Whole
{
  Whole(int);
};
void repeatedType()
{
  // warn: auto whole = Type
  Whole whole = Whole(1);
}

void sharedPredicate(std::vector<int> const& other, char const* text)
{
  // aobus-modernize-braced-initialization accepts braces for these.
  // warn: auto copy = Type{...}
  std::vector<int> copy(other);
  // warn: auto owned = Type{...}
  std::string owned(text);
}

void enumerators()
{
  // warn: use the enumerator directly
  auto mode = Mode(Mode::Last);
}

struct Flag
{
  Flag(bool);
};
struct Level
{
  operator int() const;
};
void repeatedNarrowing(Level level)
{
  // The conversion from int to bool cannot be written in braces.
  // warn: auto flag = Type(...)
  Flag flag = Flag(level);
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
void temporaries(Token& token)
{
  // Clang destroys the temporary of 'auto bound = Reference{Token{}}' at once.
  Reference bound{Token{nullptr}};
  Reference copied = {Token{nullptr}};
  Nested nested{Reference{Token{nullptr}}};
  Nested elided{Token{nullptr}};
  Member member{Token{nullptr}.id};
  Member literal{42};
  // Here the temporary ends with the declaration in either form.
  // warn: auto parenthesized = Type(...)
  Reference parenthesized(Token{nullptr});
  // warn: auto lasting = Type{...}
  Reference lasting{token};
  // warn: auto owner = Type{...}
  TokenOwner owner{Token{nullptr}};
}
struct Fallback
{
  Token const& token = Token{nullptr};
  int id;
};
template <class T> struct Both
{
  Token const& token;
  T value;
};
template <class T> void dependentTemporaries(T value, Token& token)
{
  Fallback fallback{.id = 1};
  Both<T> pair{Token{nullptr}, value};
  // warn: auto lasting = Type{...}
  Both<T> lasting{token, value};
}

// The variable does not have a type yet in 'auto node = Node{&node}'.
struct Node
{
  Node* next;
  int id;
};
void selfReferences()
{
  Node node{&node, 1};
  std::array<int, 2> steps{1, steps[0] + 1};
  // warn: primitive type should use assignment-style initialization
  int own{sizeof(own)};
  // warn: auto last = Type{...}
  Node last{&node, 2};
}

struct Inherited
{
  constexpr Inherited(long) : selected{1} {}
  constexpr explicit Inherited(int) : selected{2} {}
  int selected;
};
struct Inheriting : Inherited
{
  using Inherited::Inherited;
};
struct FromPointer
{
  FromPointer(double);
  explicit FromPointer(char const*);
};
static_assert(Inheriting{1}.selected == 2);
void explicitConstructors()
{
  // The braces would select an explicit constructor or be ambiguous.
  Inheriting inherited = 1;
  FromPointer pointer = 0;
  // warn: auto exact = Type{...}
  FromPointer exact = 1.5;
}
