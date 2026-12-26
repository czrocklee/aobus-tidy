// SPDX-License-Identifier: MIT

#include <array>
#include <bitset>
#include <cstddef>
#include <initializer_list>
#include <random>
#include <span>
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
  // warn at label: auto label = Type{...}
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

template <class T> struct ChoiceBase
{
  constexpr ChoiceBase(T) : choice(1) {}
  constexpr ChoiceBase(std::initializer_list<T>) : choice(2) {}
  int choice;
};
template <class T> struct InheritsConstructors : ChoiceBase<T>
{
  using ChoiceBase<T>::ChoiceBase;
};
template <class T> struct InheritsMember : ChoiceBase<T>
{
  using ChoiceBase<T>::choice;
  constexpr InheritsMember(T value) : ChoiceBase<T>(value) {}
};
template <class T> constexpr int choose(T value)
{
  // warn: auto inherited = Type(...)
  InheritsConstructors<T> inherited(value);
  // warn: auto own = Type{...}
  InheritsMember<T> own(value);
  return inherited.choice + own.choice;
}
static_assert(choose(0) == 2 && InheritsConstructors<int>{0}.choice == 2);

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

template <class T> void dependentSizes(T* data, int count, std::size_t size)
{
  // The count parameter is size_type even though the iterator type is dependent.
  // warn: use 'auto const narrowed = Type(...)'
  std::span<T> const narrowed(data, count);
  // warn: use 'auto exact = Type{...}'
  std::span<T> exact(data, size);
}
template void dependentSizes<int>(int*, int, std::size_t);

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
  // warn: auto copy = Type{...}
  std::vector<int> copy(other);
  // A library implementation can supply a default allocator argument alongside text.
  // warn: auto owned = Type
  std::string owned(text);
  constexpr char const* fixed = "fixed";
  // warn: auto known = Type{...}
  std::string known(fixed);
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
int mark(int);
int change(int&);
extern Level defaultLevel;
struct WithDefault
{
  WithDefault(int, int = defaultLevel);
};
struct Coordinates
{
  int x, y;
};
struct FromNumber { FromNumber(int); };
template <class> struct TwoArguments { TwoArguments(FromNumber, int); };
template <class> struct TwoReadings { TwoReadings(int, int); };
template <class> struct DefaultMarks { DefaultMarks(int = mark(1), int = mark(2)); };
template <class T> struct DefaultValue { DefaultValue(int, T = 1); };
template <class T> void unresolvedOrder(int n, volatile int& first, volatile int& second)
{
  // warn: auto samples = Type(...)
  TwoReadings<T> samples(first, second);
  // Converting even a literal can run user code before reading n.
  // warn: auto pair = Type(...)
  TwoArguments<T> pair(1, n);
  // warn: auto converted = Type(...)
  DefaultValue<T> converted(mark(1));
  DefaultMarks<T> marks;
  // warn: auto braced = Type{...}
  DefaultMarks<T> braced{};
}
void argumentOrder(int& value, int other, Level level, volatile int& first, volatile int& second)
{
  // warn: auto calls = Type(...)
  Pair calls(mark(1), mark(2));
  // warn: auto changed = Type(...)
  Pair changed(change(value), value);
  // warn: auto converted = Type(...)
  Pair converted(value, level);
  // warn: auto samples = Type(...)
  Pair samples(first, second);
  // warn: auto implicit = Type(...)
  WithDefault implicit(mark(1));
  // warn: auto aggregate = Type{...}
  Coordinates aggregate(mark(1), mark(2));
  // warn: auto reads = Type{...}
  Pair reads(value, other);
  // warn: auto single = Type{...}
  Pair single(1, mark(2));
  // warn: auto ordered = Type{...}
  Pair ordered{mark(1), mark(2)};
}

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

template <class T> struct Row
{
  Reference key;
  T data;
};
template <class T> constexpr int readRow(T value)
{
  Row<T> row{{Token{nullptr, 42}}, value};
  return row.key.token.id;
}
static_assert(readRow(0) == 42);

template <class T> void nestedReferences(Token const& token, T value)
{
  Row<T> designated{.key = {Token{nullptr}}, .data = value};
  Row<T> elided{Token{nullptr}, value};
  // warn: auto stable = Type{...}
  Row<T> stable{{token}, value};
  // Only the unrelated value is a temporary.
  // warn: auto separate = Type{...}
  Row<T> separate{{token}, T{}};
}

template <class T> struct Keyed
{
  T const& key;
  int tag;
};
template <class T, class U> constexpr int readKey(short number, T input, U const& key)
{
  // Converting an lvalue to the reference's type can create a temporary.
  Keyed<U> converted{number, 0};
  Keyed<U> dependent{input, 0};
  // warn: auto stable = Type{...}
  Keyed<U> stable{key, 0};
  return converted.key + dependent.key + stable.key;
}
static_assert(readKey(1, short{2}, 3) == 6);

struct MemberGroup { Member entry; };
template <class T> struct GroupRow
{
  MemberGroup group;
  T data;
};
template <class T> constexpr int readMember(int id, T value)
{
  GroupRow<T> nested{42, value};
  // warn: auto stable = Type{...}
  GroupRow<T> stable{id, T{}};
  return nested.group.entry.id + stable.group.entry.id;
}
static_assert(readMember(1, 0) == 43);

// Only the active member of the union consumes a clause before the reference.
template <class T> struct Tagged
{
  union Prefix { int first; double other; } prefix;
  int const& key;
  T value;
};
template <class T> constexpr int readTagged(int key)
{
  Tagged<T> flat{1, 42, key};
  // warn: auto stable = Type{...}
  Tagged<T> stable{1, key, T{}};
  return flat.key + stable.key;
}
static_assert(readTagged<int>(1) == 43);

template <class T> struct Samples
{
  int values[2];
  T const& key;
  int count = 0;
};
template <class T> constexpr int readSamples(int value, T const& key)
{
  // Both array elements precede the reference, even when the last field uses its default.
  Samples<T> elided{1, value, T{42}};
  Samples<T> spelled{{1, value}, T{42}};
  // warn: auto stable = Type{...}
  Samples<T> stable{{1, value}, key, 2};
  // warn: auto flat = Type{...}
  Samples<T> flat{1, value, key};
  return elided.key + spelled.key + stable.key + flat.key;
}
static_assert(readSamples(1, 1) == 86);

template <class T> struct Group
{
  T prefix;
  int const& key;
};
template <class T> constexpr int readGroup(int value)
{
  Group<T> shifted{1, value, 42};
  Group<T> nested{{1, value}, value};
  // warn: auto stable = Type{...}
  Group<int[2]> stable{{1, value}, value};
  return shifted.key + nested.key + stable.key;
}
static_assert(readGroup<int[2]>(1) == 44);

struct FirstReference { int const& first; int second; };
template <class T> constexpr int readFirst(int value)
{
  Group<T> row{{42, value}, value};
  return row.prefix.first;
}
static_assert(readFirst<FirstReference>(0) == 42);

template <class> struct Amount { int value; };
template <class Tag> constexpr int amounts(long wide, int exact)
{
  // warn: auto narrowed = Type(...)
  Amount<Tag> narrowed(wide);
  // warn: auto same = Type{...}
  Amount<Tag> same(exact);
  return narrowed.value + same.value;
}
static_assert(amounts<void>(3, 4) == 7);

template <class Outer> struct FramedAmount
{
  template <class Inner> struct Part { Outer value; };
  static void store(int n)
  {
    // The int in Part<int> is Inner, not the type of the field.
    // warn: auto narrowed = Type(...)
    Part<int> narrowed(n);
  }
};
template struct FramedAmount<short>;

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

// Only direct initialization considers an explicit conversion operator.
struct Converted;
struct Converting
{
  constexpr explicit operator Converted() &&;
  constexpr operator long() const { return 1; }
};
struct Converted
{
  int selected;
  constexpr Converted(int value) : selected{value} {}
  constexpr Converted(Converting const&) : selected{1} {}
};
constexpr Converting::operator Converted() && { return Converted{2}; }
constexpr int selectImplicit()
{
  Converted converted = Converting{};
  return converted.selected;
}
static_assert(selectImplicit() == 1 && Converted{Converting{}}.selected == 2);
// A constructor without a template is better than an operator that is one.
struct GenericSource
{
  template <class T> constexpr explicit operator T() const { return T(2); }
};
struct Taker
{
  int selected;
  constexpr explicit Taker(int value) : selected{value} {}
  constexpr Taker(GenericSource const&) : selected{1} {}
};
static_assert(Taker{GenericSource{}}.selected == 1);
void explicitConversions(GenericSource const& source, Converted const& other)
{
  Converted converted = Converting{};
  // warn: auto taker = Type{...}
  Taker taker = source;
  // warn: auto copied = Type{...}
  Converted copied = other;
}

// A suffix cannot follow a macro at the end of the literal.
#define SUFFIX "world"
void joinedLiterals()
{
  // warn: auto joined = Type{...}
  std::string joined("hello " SUFFIX);
  // warn: prefer standard literals 'auto adjacent = "..."s'
  std::string adjacent("hello " "world");
}

// A declaration in any scope can hide the name of a class.
struct Hidden
{
  int value;
};
struct HidingMember
{
  int Hidden;
  void method() { struct Hidden hidden{1}; }
};
struct HidingBase : HidingMember
{
  void inherited() { struct Hidden hidden{1}; }
};
void hiddenNames()
{
  struct Local
  {
    int value;
  };
  // warn: auto visible = Type{...}
  struct Hidden visible{1};
  {
    int Local = 0;
    struct Local local{1};
  }
}

struct Wrapped
{
  explicit Wrapped(std::string const& name);
};

// The remaining elements have no initializer in the source.
void partlyFilled()
{
  // warn: auto filled = Type{...}
  std::array<int, 4> filled = {1, 2};
}

// Clang does not count reading a constant as a use of it.
struct Constants
{
  static const int first = 1;
  void use(Constants const& other)
  {
    // warn: auto constants = Type{...}
    std::array<int, 2> constants = {first, 2};
    // warn: auto members = Type{...}
    std::array<int, 2> members = {other.first, this->first};
  }
};

// Clang does not analyze an argument that depends on the class of 'this'.
template <class T> struct Holder
{
  std::string name;
  T value;
  void use()
  {
    // warn: auto view = Type{...}
    Wrapped view(name);
  }
};
template struct Holder<int>;

struct Rounded
{
  Rounded(int value);
};
struct Rounding
{
  Rounded rounded;
};
struct Rounds
{
  Rounds(Rounded value);
};
void narrowingOnTheWay(double number)
{
  // Only new braces make a difference to GCC, which rejects narrowing on the way to a class.
  // warn: auto written = Type{...}
  Rounding written = {number};
  // warn: auto added = Type(...)
  Rounds added(number);
}

// auto would lose volatile.
void qualified()
{
  volatile Hidden changing{1};
  // warn: use 'auto const fixed = Type{...}'
  const Hidden fixed{1};
  // warn: use 'constexpr auto origin = Type{...}'
  constexpr Hidden origin{1};
  static_assert(origin.value == 1);
  // warn: use 'constexpr auto name = Type{...}'
  constexpr std::string_view name{"value"};
  static_assert(name.size() == 5);
}

// auto cannot name the variable in its own initializer, not even in a type or an unevaluated operand.
void hiddenSelfReferences()
{
  std::array<int, 1> cast{static_cast<decltype(cast)::value_type>(1)};
  std::array<int, 1> lambda{[] { return static_cast<int>(sizeof(decltype(lambda))); }()};
  std::array<int, 1> argument{std::integral_constant<int, sizeof(argument)>::value};
  std::array<int, 1> trait{static_cast<int>(std::is_same_v<decltype(trait), int>)};
  // warn: use 'auto other = Type{...}'
  std::array<int, 1> other{1};
  // warn: use 'auto same = Type{...}'
  std::array<int, 1> same{static_cast<int>(sizeof(decltype(other)))};
}

// T() clears the object before the constructors of its members run. T{} leaves that to them.
struct Unset
{
  int value;
  constexpr Unset() {}
};
struct Cleared
{
  Unset member;
};
static_assert(__builtin_constant_p(Cleared().member.value) && !__builtin_constant_p(Cleared{}.member.value));
void clearing()
{
  // warn: use 'auto cleared = Type(...)'
  Cleared cleared = Cleared();
  // warn: use 'auto braced = Type{...}'
  Cleared braced = Cleared{};
}

// Braces can deduce another class, and narrow for an inherited constructor.
template <class T> struct Deduced
{
  constexpr Deduced(int) {}
};
Deduced(int) -> Deduced<int>;
Deduced(std::initializer_list<int>) -> Deduced<char>;
struct Short
{
  explicit Short(short);
};
struct InheritingShort : Short
{
  using Short::Short;
};
void otherForms(int count)
{
  // warn: use 'auto deduced = Type(...)'
  Deduced deduced(1);
  // warn: use 'auto inherited = Type(...)'
  InheritingShort inherited(count);
}

// 'auto Value = Value{1}' would refer to the variable instead of the type.
struct Value
{
  using Inner = Value;
  Value(int);
};
template <class T, int N = 1> struct Boxed
{
  using Inner = Boxed;
  Boxed(int);
};
namespace space
{
  struct Other
  {
    Other(int);
  };
} // namespace space
using Alias = Value;
constexpr int size = 1;
void sameName()
{
  {
    Value Value{1};
  }
  {
    Alias Alias(1);
  }
  {
    Boxed<int> Boxed{1};
  }
  {
    Boxed<Value> Value{1};
  }
  {
    Boxed<Boxed<Value*>> Value{1};
  }
  {
    Boxed<int, size> size{1};
  }
  {
    Boxed<int, sizeof(Value)> Value{1};
  }
  {
    decltype(Value{1}) Value{1};
  }
  {
    std::vector<Value> Value{1, 2};
  }
  {
    using space::Other;
    Other Other{1};
  }
  {
    // warn: use 'auto Alias = Type{...}'
    Value Alias{1};
  }
  // A variable cannot stand before '::'.
  {
    // warn: use 'auto Value = Type{...}'
    Value::Inner Value{1};
  }
  {
    // warn: use 'auto Value = Type{...}'
    ::Value Value{1};
  }
  {
    // warn: use 'auto space = Type{...}'
    space::Other space{1};
  }
  {
    // warn: use 'auto Other = Type{...}'
    space::Other Other{1};
  }
  {
    Boxed<Value>::Inner Value{1};
  }
}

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
  Variadic second(1, object);
  // warn: use 'auto third = Type{...}'
  Variadic third(1, 2);
}
#pragma clang diagnostic pop

struct Leaf
{
  int value;
  constexpr Leaf() : value(42) {}
  constexpr Leaf(Leaf const&) {}
};
struct LeafHolder
{
  Leaf leaf;
};
constexpr LeafHolder leafSource{};
struct CopiesLeaf
{
  LeafHolder copy = leafSource;
};
constexpr bool copiesLeaf()
{
  // warn: use 'auto cleared = Type(...)'
  CopiesLeaf cleared = CopiesLeaf();
  return cleared.copy.leaf.value == 0;
}
static_assert(copiesLeaf());

// Names of templates among the template arguments.
template<class> struct Element
{
};
template<class Type> constexpr int kSize = sizeof(Type);
template<class Type> concept Small = sizeof(Type) < 9;
template<template<class> class Template> struct Applied
{
  int count;
};
template<auto Value> struct Constant
{
  int count;
};
template<template<class...> class... Templates> struct Many
{
  int count;
};
namespace nested
{
  template<class> struct Element
  {
  };
} // namespace nested
void templateNames()
{
  {
    Many<nested::Element, Element> Element{1};
  }
  Applied<Element> Element{1};
  {
    // warn: auto Element = Type{...}
    Applied<nested::Element> Element{1};
  }
  Constant<kSize<int>> kSize{1};
  Constant<Small<int>> Small{1};
  // warn: auto vector = Type{...}
  Many<std::vector, std::pair> vector{1};
  // warn: auto applied = Type{...}
  Applied<nested::Element> applied{1};
}
template<class Type>
void templateNamesInTemplate()
{
  Applied<Element> Element{1};
  Constant<Small<Type>> Small{1};
}
