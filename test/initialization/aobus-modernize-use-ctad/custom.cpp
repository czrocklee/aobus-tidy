// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors
// option: IgnoredTemplates=other::Tag;net::Box;lib::v1::Exempt;::BoxAlias

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

struct Item
{
  int id;
};

namespace net
{
  template <class T> struct Box
  {
    explicit Box(T) {}
  };
} // namespace net

template <class T> struct Box
{
  explicit Box(T) {}
  Box(T, T) {}
};

// IgnoredTemplates exempts only the named template, and only from removing arguments.
net::Box<Item> preserved{Item{}};
// warn: consider using CTAD
Box<Item> candidate{Item{}};
Box good{Item{}};
Box<int> explicitNumber{1};
// warn: CTAD deduces primitive template arguments
Box number{1};
// warn: CTAD deduces primitive template arguments
net::Box ignoredNumber{1};

struct SpecialItem : Item
{
};

void baseConversions(SpecialItem& special)
{
  Item& base = special;
  // warn: consider using CTAD
  Box<Item> exact{base};
  Box<Item> sliced{special};
  // warn at Box: consider using CTAD
  auto explicitBase = Box<Item>{static_cast<Item>(special)};
  auto converted = Box<Item*>{&special};
  Item items[2]{};
  // warn at Box: consider using CTAD
  auto decayed = Box<Item*>{items};
  static_assert(std::is_same_v<decltype(Box{special}), Box<SpecialItem>>);
  static_assert(std::is_same_v<decltype(Box{&special}), Box<SpecialItem*>>);
}

template <class T> struct Value
{
  constexpr Value(T input) : value(input) {}
  T value;
};

constexpr bool preservesReference()
{
  Item source{1};
  Value<Item&> reference(source);
  Value copy(source);
  ++source.id;
  return reference.value.id == 2 && copy.value.id == 1;
}
static_assert(preservesReference());

template <class T> Value<T> store(Item& source)
{
  Value<T> original(source);
  auto temporary = Value<T>{source};
  // warn: consider using CTAD
  Value<Item> fixed(source);
  // warn: consider using CTAD
  auto copy = Value<Item>{source};
  return original;
}
template Value<Item> store<Item>(Item&);
template Value<Item&> store<Item&>(Item&);

template <class T> struct Borrow
{
  Borrow(T&);
  Borrow(Box<T> const&);
};

template <class T> struct Pointee
{
  Pointee(T*);
  Pointee(T const&);
};

struct Smart
{
  operator Item*() const;
};

template <class T> struct Holder
{
  Holder(std::optional<T> const&);
};

template <class T> using Alias = Box<T>;
template <class T> using KeyedPair = std::pair<Item, std::type_identity_t<T>>;

void conversions(Item item, Smart smart, std::optional<Item> const& opt)
{
  Pointee<Item> converted(smart);
  static_assert(std::is_same_v<decltype(Pointee(smart)), Pointee<Smart>>);
  // warn: consider using CTAD
  Pointee<Item> typed(static_cast<Item*>(smart));
  auto wrapped = Holder<Item>{item};
  // warn: consider using CTAD
  auto exact = Holder<Item>{opt};
  KeyedPair<Item> keyed{item, item};
  // warn: consider using CTAD
  Alias<Item> alias{item};
}

void qualifiers(Item& item, Item const& read, Box<Item&> const& boxed)
{
  Box<Item const> immutable(read);
  auto qualified = Borrow<Item volatile>{item};
  auto pointer = Box<Item* const>{&item};
  auto reference = Box<Item&&>{Item{}};
  // warn: consider using CTAD
  Box<Item> plain(read);
  // warn: consider using CTAD
  auto pointee = Box<Item const*>{&read};
  static_assert(std::is_same_v<decltype(Box{read}), Box<Item>>);

  std::pair<Item const, Item> key(read, item);
  auto tied = std::pair<Item, Item&>{item, item};
  // warn: consider using CTAD
  auto pair = std::pair<Item, Item const*>{read, &read};
  static_assert(std::is_same_v<decltype(std::pair{read, item}), std::pair<Item, Item>>);

  Pointee<Item const> losesConst(read);
  Pointee<Item const> addsConst(&item);
  // warn: consider using CTAD
  Pointee<Item> unqualified(read);
  // These patterns deduce the qualifier or reference rather than dropping it.
  // warn: consider using CTAD
  Borrow<Item const> borrowed(read);
  // warn: consider using CTAD
  Pointee<Item const> inferred(&read);
  static_assert(std::is_same_v<decltype(Pointee{&read}), Pointee<Item const>>);
  static_assert(std::is_same_v<decltype(Pointee{&item}), Pointee<Item>>);
  // warn: consider using CTAD
  Borrow<Item&> extracted(boxed);
  static_assert(std::is_same_v<decltype(Borrow{boxed}), Borrow<Item&>>);
}

template <class T> struct Wrapped
{
  Wrapped(T) {}
};

template <class T> Wrapped(Wrapped<T>) -> Wrapped<Wrapped<T>>;

template <class T> struct Marked
{
  explicit Marked(T) {}
};
Marked(Marked<SpecialItem> const&) -> Marked<Marked<SpecialItem>>;

void nestedBoxes(Box<Item> const& inner, net::Box<Item> other, Wrapped<Item> wrapped, Marked<SpecialItem> special)
{
  Box<Box<Item>> nested{
    // warn: consider using CTAD
    Box<Item>{Item{}}};
  Box<Box<Item>> parenthesized(inner);
  auto temporary = Box<Box<Item>>{inner};
  static_assert(std::is_same_v<decltype(Box{inner}), Box<Item>>);
  // warn: consider using CTAD
  Box<Box<Item>> two{inner, inner};
  // warn: consider using CTAD
  Box<net::Box<Item>> distinct{other};
  // warn: consider using CTAD
  Wrapped<Wrapped<Item>> guided{wrapped};
  static_assert(std::is_same_v<decltype(Wrapped{wrapped}), decltype(guided)>);
  // warn: consider using CTAD
  Marked<Marked<SpecialItem>> specific{special};
  static_assert(std::is_same_v<decltype(Marked{special}), decltype(specific)>);
}

template <class T> struct Held
{
  Held(T) {}
};
explicit Held(Held<Item>) -> Held<Held<Item>>;

void explicitGuide(Held<Item> inner)
{
  Held<Held<Item>> copy = {inner};
  // warn: consider using CTAD
  Held<Held<Item>> direct{inner};
  static_assert(std::is_same_v<decltype(Held{inner}), decltype(direct)>);
}

template <class T> struct Rewrapped
{
  Rewrapped(T) {}
};
template <class T> Rewrapped(Rewrapped<T>) -> Rewrapped<Rewrapped<T>>;
Rewrapped(Rewrapped<SpecialItem>) -> Rewrapped<SpecialItem>;

void competingGuides(Rewrapped<SpecialItem> inner)
{
  Rewrapped<Rewrapped<SpecialItem>> nested{inner};
  static_assert(std::is_same_v<decltype(Rewrapped{inner}), decltype(inner)>);
}

template <class T> struct RefBox
{
  RefBox(T) {}
};

RefBox(RefBox<Item> const volatile&) -> RefBox<RefBox<Item>>;
RefBox<Item> makeRefBox();

void referenceGuide()
{
  RefBox<RefBox<Item>> nested{makeRefBox()};
  static_assert(std::is_same_v<decltype(RefBox{makeRefBox()}), RefBox<Item>>);
}

template <class T> void dependent(T value)
{
  auto boxed = Box{value};
}

#define INSPECT(expr) static_cast<void>(expr)
#define MAKE_BOX() Box{42}
#define FORWARD(expr) INSPECT(expr)

void primitives()
{
  using Count = std::size_t;
  // warn: CTAD deduces primitive template arguments
  auto count = std::atomic{Count{0}};
  auto explicitCount = std::atomic<Count>{0};
  // warn: CTAD deduces primitive template arguments
  auto parenthesized = Box(42);
  // warn: CTAD deduces primitive template arguments
  auto mixed = std::tuple{Item{}, 'a'};
  auto spelled = std::tuple<Item, char>{Item{}, 'a'};
  auto objects = std::tuple{Item{}, std::byte{1}};
  // warn: CTAD deduces primitive template arguments
  auto maybe = std::optional{1};
  // warn: CTAD deduces primitive template arguments
  auto list = std::vector{1, 2, 3};
  auto explicitList = std::vector<int>{1, 2, 3};

  // warn: use std::to_array<T>({...}) so the size stays deduced
  auto values = std::array{1, 2, 3};
  // warn: use std::to_array<T>({...}) so the size stays deduced
  std::array const moreValues{1.0F, 2.0F};
  auto explicitValues = std::to_array<int>({1, 2, 3});
  // warn: CTAD deduces primitive template arguments
  std::array copied{values};
  // warn: CTAD deduces primitive template arguments
  auto elided = std::array{std::array<int, 1>{1}};
  // warn: CTAD deduces primitive template arguments
  auto view = std::span{values};
  auto dynamic = std::span<int>{values.data(), values.size()};

  // warn: CTAD deduces primitive template arguments
  INSPECT(Box{42});
  static_cast<void>(MAKE_BOX());
  INSPECT(MAKE_BOX());
  FORWARD(MAKE_BOX());
  // warn: CTAD deduces primitive template arguments
  FORWARD(Box{43});
  dependent(42);
}

#undef FORWARD
#undef INSPECT
#undef MAKE_BOX

template <class T> struct PointerInput { PointerInput(T*); };
template <class T> struct PointerInput<T*> { PointerInput(T*); };
template <class T> struct PointerOnly;
template <class T> struct PointerOnly<T*> { PointerOnly(T*); };

void partialSpecializations(Item* item)
{
  PointerInput<Item*> wrapped{item};
  static_assert(std::is_same_v<decltype(PointerInput{item}), PointerInput<Item>>);
  PointerOnly<Item*> noPrimaryGuide{item};
  // warn: consider using CTAD
  PointerInput<Item> direct{item};
}

template <class T> struct Fallback
{
  Fallback(std::type_identity_t<T>) {}
  Fallback(T, std::type_identity_t<T>) {}
};

void pointerConversions(Item* item)
{
  // warn: consider using CTAD
  auto typed = std::atomic<Item*>{static_cast<Item*>(nullptr)};
  auto null = std::atomic<Item*>{nullptr};
  auto braced = std::atomic<Item*>{{nullptr}};
  std::atomic<Item*> zero{0};
  // warn: consider using CTAD
  auto member = Box<int Item::*>{&Item::id};
  auto nullMember = Box<int Item::*>{nullptr};

  // A braced fallback doesn't participate in deduction; a bare nullptr conflicts with T.
  // warn: consider using CTAD
  auto contextual = Box<Item*>{item, {nullptr}};
  auto conflict = Box<Item*>{item, nullptr};
  // warn: consider using CTAD
  auto converted = Fallback<Item*>{item, nullptr};
  auto noDeduction = Fallback<Item*>{item};

  // warn: consider using CTAD
  auto pair = std::pair<Item*, Item*>{item, item};
  auto missingSecond = std::pair<Item*, Item*>{item, {nullptr}};
  // warn: consider using CTAD
  auto mixed = std::tuple<Item*, std::nullptr_t>{item, nullptr};
  auto changed = std::tuple<Item*, Item*>{item, nullptr};
  // The copy and pair deduction guides would unwrap the single element.
  auto nested = std::tuple<std::tuple<Item*, std::nullptr_t>>{mixed};
  auto unpacked = std::tuple<std::pair<Item*, Item*>>{pair};
}

template <class T> struct Bag
{
  Bag(std::initializer_list<T>) {}
  Bag(T const*, T const*) {}
};

void contextualLists(Item item)
{
  Box<Item> aggregate{{1}};
  Box<Value<Item>> constructed{{item}};
  // warn: consider using CTAD
  Box<Item> mixed{item, {1}};
  auto tuple = std::tuple<Value<Item>, Value<Item>>{{item}, {item}};
  using Items = std::initializer_list<Item>;
  auto pair = std::pair<Items, Items>{{item}, {item}};
  auto bag = Bag<Item>{{1}, {2}};
  auto deque = std::deque<Item>{{1}, {2}};
  // warn: consider using CTAD
  auto mixedVector = std::vector<Item>{Item{1}, {2}};
  // warn: consider using CTAD
  auto mixedDeque = std::deque<Item>{Item{1}, {2}};
  static_assert(std::is_same_v<decltype(mixedVector), decltype(std::vector{Item{1}, {2}})>);
  static_assert(std::is_same_v<decltype(mixedDeque), decltype(std::deque{Item{1}, {2}})>);
  auto sliced = std::vector<Item>{SpecialItem{}};
  // warn: consider using CTAD
  auto typed = std::deque<Item>{Item{1}, Item{2}};
}

void initializerLists(Item* item)
{
  // warn: consider using CTAD
  auto typed = Bag<Item*>{item, static_cast<Item*>(nullptr)};
  auto conflict = Bag<Item*>{item, nullptr};
  auto nestedNull = Bag<Item*>{{nullptr}};
  auto qualified = Bag<Item const>{Item{}};
  auto contextual = Box<std::initializer_list<Item*>>{{item}};
  // Without <Item>, the initializer-list constructor wins and deduces Bag<Item*>.
  auto range = Bag<Item>{item, item + 1};

  // warn: consider using CTAD
  auto rows = std::vector<Item>{Item{1}, Item{2}};
  auto contextualRows = std::vector<Item>{{1}, {2}};
  auto filled = std::vector<Item>(10, Item{});
  auto copy = std::vector<Item>{rows};
  auto nested = std::vector<std::vector<Item>>{rows};
  // warn: consider using CTAD
  auto matrix = std::vector<std::vector<Item>>{rows, rows};
  static_assert(std::is_same_v<decltype(std::vector{rows}), decltype(rows)>);
}

struct Alternate
{
};

template <class Encoding = Item> struct Input
{
  template <class View> explicit Input(View const&) {}
};

template <class View> Input(View const&) -> Input<Item>;

template <class T = Item const> struct Qualified
{
  Qualified(Item) {}
};

template <class T, int N = 10> struct Buffer
{
  Buffer(T) {}
};

template <class... Ts> struct Packed
{
  template <class... Us> Packed(Us&&...) {}
};

int key;
template <int* Key> struct Keyed
{
  Keyed(Item) {}
};

void nonDeducedArguments(Item* item)
{
  // warn: consider using CTAD
  auto sameGuide = Input<Item>{item};
  auto differentGuide = Input<Alternate>{item};
  auto differentCv = Qualified<Item>{Item{}};
  // warn: consider using CTAD
  auto sameCv = Qualified<Item const>{Item{}};
  auto differentSize = Buffer<Item, 5>{Item{}};
  auto unrelatedPack = Packed<Item*, Item*>{item, nullptr};
  auto address = Keyed<&key>{Item{}};
}

struct Rows : std::vector<Item>
{
};

void derivedFromTheTemplate(Rows const& rows, Rows const& more)
{
  auto table = std::vector<Rows>{rows};
  static_assert(std::is_same_v<decltype(std::vector{rows}), std::vector<Item>>);
  // warn: consider using CTAD
  auto tables = std::vector<Rows>{rows, more};
  static_assert(std::is_same_v<decltype(std::vector{rows, more}), decltype(tables)>);
}

template <class T> struct Cell
{
  Cell(T const&) {}
  template <class U> auto convert(U const& other) const { return Cell<U>{other}; }
  auto item(Item const& other) const
  {
    // Inside the template, Cell names the current specialization.
    static_assert(std::is_same_v<decltype(Cell{other}), Cell>);
    return Cell<Item>{other};
  }
  static Cell<Item> shared;
};
// warn: consider using CTAD
template <class T> Cell<Item> Cell<T>::shared{Item{}};

struct Cells : Cell<Alternate>
{
  Cells() : Cell{Alternate{}} {}
  void add(Item const& other)
  {
    Cell<Item> inherited{other};
    auto temporary = Cell<Item>{other};
    // warn: consider using CTAD
    auto qualified = ::Cell<Item>{other};
    // warn: consider using CTAD
    auto unrelated = Box<Item>{other};
    struct Local
    {
      Item item;
      Cell<Item> cell{item};
    };
  }
};

template <class T> struct Slot
{
  explicit Slot(T const&) {}
  explicit Slot(T*) {}
};
template <class T> struct Param
{
  explicit Param(T const&) {}
  explicit Param(std::vector<T> const&) {}
};
template <class T> struct Forwarding
{
  Forwarding(T const&) {}
  Forwarding(T&&) {}
};
template <class T> struct Mutable
{
  Mutable(Box<T> const&) {}
  Mutable(T&) {}
};
struct Handle
{
  operator int() const;
};
template <class T> struct Limited
{
  Limited(T const&, int) {}
  Limited(T const*, long) {}
};
template <class T> struct Guided
{
  Guided(T const&) {}
};
Guided(Item) -> Guided<Alternate>;
template <class T>
concept CanDeduceGuided = requires(T value) { Guided{value}; };

void competingConstructors(Item* ptr, std::vector<Item> const& row, Item& item, Box<Item>& box)
{
  auto slot = Slot<Item*>{ptr};
  static_assert(std::is_same_v<decltype(Slot{ptr}), Slot<Item>>);
  auto pointee = Pointee<Item*>{ptr};
  static_assert(std::is_same_v<decltype(Pointee{ptr}), Pointee<Item>>);
  auto param = Param<std::vector<Item>>{row};
  static_assert(std::is_same_v<decltype(Param{row}), Param<Item>>);
  // The parameter accepts the lvalue without adding const, so it outranks the more specific one.
  auto bound = Mutable<Item>{box};
  static_assert(std::is_same_v<decltype(Mutable{box}), Mutable<Box<Item>>>);
  auto guided = Guided<Item>{item};
  static_assert(!CanDeduceGuided<Item>);

  // These alternatives deduce the same argument or cannot accept the input.
  // warn: consider using CTAD
  auto copied = Forwarding<Item>{item};
  // warn: consider using CTAD
  auto moved = Forwarding<Item>{Item{}};
  // warn: consider using CTAD
  auto value = Param<Item>{item};
  // warn: consider using CTAD
  auto limited = Limited<Item>{item, 1};
  static_assert(std::is_same_v<decltype(Forwarding{item}), decltype(copied)>);
  static_assert(std::is_same_v<decltype(Param{item}), decltype(value)>);
  static_assert(std::is_same_v<decltype(Limited{item, 1}), decltype(limited)>);
}

extern Box<Item> external;
// warn: consider using CTAD
Box<Item> external{Item{}};
struct Statics
{
  static Box<Item> cell;
};
// warn: consider using CTAD
Box<Item> Statics::cell{Item{}};

void overloaded(int);
void overloaded(Item);
template <class T> void generic(T);
struct Methods
{
  void method(int);
  void method(Item);
};
void functionSets()
{
  // An overload set has no type to deduce from.
  auto one = Box<void (*)(Item)>{&overloaded};
  auto several = std::vector<void (*)(Item)>{&overloaded, overloaded};
  auto instantiated = Box<void (*)(Item)>{generic};
  auto member = Box<void (Methods::*)(Item)>{&Methods::method};
}

template <class T, class Id = std::uint32_t> struct Numbered
{
  explicit Numbered(T) {}
};
template <class T> struct Counted : Box<T>
{
  using Box<T>::Box;
};
void hiddenPrimitives(Item item)
{
  // Deduction would hide the primitive Id, which this check asks to spell out.
  auto numbered = Numbered<Item>{item};
  // Constructors are inherited by deduction only from C++23, which compilers do not implement alike.
  auto counted = Counted<Item>{item};
}

std::mutex mutex;
void declarators()
{
  // One deduced type must serve every declarator.
  std::unique_lock<std::mutex> held{mutex}, spare;
  // warn: consider using CTAD
  std::lock_guard<std::mutex> const guard{mutex};
}

template <class A, class B> struct Node
{
};
using Node1 = Node<Item, Item>;
using Node2 = Node<Node1, Node1>;
using Node3 = Node<Node2, Node2>;
using Node4 = Node<Node3, Node3>;
using Node5 = Node<Node4, Node4>;
using Node6 = Node<Node5, Node5>;
using Node7 = Node<Node6, Node6>;
using Node8 = Node<Node7, Node7>;
using Node9 = Node<Node8, Node8>;
using Node10 = Node<Node9, Node9>;
using Node11 = Node<Node10, Node10>;
using Node12 = Node<Node11, Node11>;
using Node13 = Node<Node12, Node12>;
using Node14 = Node<Node13, Node13>;
using Node15 = Node<Node14, Node14>;
using Node16 = Node<Node15, Node15>;
template <class T> struct Tree
{
  Tree(T, Node16) {}
};
// The type has 2^16 leaves but only 16 distinct levels.
void sharedSubtrees(Item item, Node16 node)
{
  // warn: consider using CTAD
  auto tree = Tree<Item>{item, node};
}

void otherForms(Item first, Item second, std::string text)
{
  // warn: consider using CTAD
  std::vector<Item> braced{first, second};
  // warn: consider using CTAD
  std::set<std::string> names{text, text};
  // warn: consider using CTAD
  auto hashed = std::unordered_set<std::string>{text, text};
  // warn: consider using CTAD
  auto cast = Box<Item>(first);
  // warn: consider using CTAD
  auto* allocated = new Box<Item>{first};
  // warn: CTAD deduces primitive template arguments
  auto* numbers = new std::vector{1, 2, 3};
  static_assert(std::is_same_v<decltype(std::vector{first, second}), decltype(braced)>);
  static_assert(std::is_same_v<decltype(std::set{text, text}), decltype(names)>);
  static_assert(std::is_same_v<decltype(std::unordered_set{text, text}), decltype(hashed)>);
}

template <class T> struct Outer
{
  template <class U> struct Inner
  {
    Inner(U) {}
  };
};
template <class T> struct Special
{
  Special(T const&) {}
};
template <> struct Special<Item>
{
  Special(Item) {}
  Special(Item*) {}
};
void unsupportedTemplates(Item item)
{
  // A closure type cannot be written.
  auto closure = std::pair{0, [] {}};
  auto nested = Outer<Item>::Inner<Item>{item};
  // Only the primary template provides deduction guides.
  auto special = Special<Item>{&item};
}

namespace lib::inline v1
{
  template <class T> struct Exempt
  {
    Exempt(T) {}
  };
} // namespace lib::inline v1
template <class T> using ExemptAlias = lib::Exempt<T>;
template <class T> using BoxAlias = Box<T>;
void ignoredNames(Item item)
{
  auto visible = lib::Exempt<Item>{item};
  auto alias = ExemptAlias<Item>{item};
  auto exemptAlias = BoxAlias<Item>{item};
}

namespace guides
{
  struct Other
  {
    Other(Item) {}
  };

  // Two elements, but only one parameter to compare.
  template <class T> struct Pointers
  {
    Pointers(std::initializer_list<T>) {}
  };
  template <class T> Pointers(std::initializer_list<T>) -> Pointers<T*>;

  // The constructor cannot deduce T, and the guide is not viable.
  template <class T> struct Constrained
  {
    Constrained(std::initializer_list<Item>) {}
  };
  template <class T>
    requires(sizeof(T) > sizeof(Item))
  Constrained(std::initializer_list<T>) -> Constrained<T>;

  // The default supplies another type than the guide.
  template <class T = Item> struct Defaulted
  {
    Defaulted(std::initializer_list<Item>) {}
  };
  template <class T>
    requires(sizeof(T) > sizeof(Item))
  Defaulted(std::initializer_list<T>) -> Defaulted<Other>;

  template <class T> struct Usable
  {
    Usable(std::initializer_list<Item>) {}
  };
  template <class T> Usable(std::initializer_list<T>) -> Usable<T>;

  // Overload resolution cannot choose between the guides.
  template <class T> struct Ambiguous
  {
    Ambiguous(T) {}
  };
  Ambiguous(Item) -> Ambiguous<Item>;
  Ambiguous(Item const&) -> Ambiguous<Item>;

  template <class T> struct Repeated
  {
    Repeated(T) {}
  };
  Repeated(Item) -> Repeated<Item>;

  // T&& in a guide accepts an lvalue as well.
  template <class T> struct Forwarded
  {
    Forwarded(T) {}
  };
  template <class T> Forwarded(T&&) -> Forwarded<Other>;

  template <class T> struct Explicit
  {
    Explicit(T) {}
  };
  explicit Explicit(Item) -> Explicit<Item>;

  // Swapped parameters are not more specialized.
  template <class T, class U> struct Swapped
  {
    Swapped(T, U) {}
  };
  template <class A, class B> Swapped(B, A) -> Swapped<A, B>;

  void run(Item item, Other other)
  {
    // Would be Pointers<Item*>.
    Pointers<Item> pointers{item, item};
    Constrained<Item> constrained{item, item};
    Defaulted<Other> defaulted{item, item};
    static_assert(std::is_same_v<decltype(Defaulted{item, item}), Defaulted<Item>>);
    // warn: consider using CTAD
    Usable<Item> usable{item, item};
    static_assert(std::is_same_v<decltype(Usable{item, item}), Usable<Item>>);
    Ambiguous<Item> ambiguous{Item{}};
    // warn: consider using CTAD
    Repeated<Item> repeated{item};
    static_assert(std::is_same_v<decltype(Repeated{item}), Repeated<Item>>);
    Forwarded<Item> forwarded{item};
    static_assert(std::is_same_v<decltype(Forwarded{item}), Forwarded<Other>>);
    Explicit<Item> copied = {item};
    // warn: consider using CTAD
    Explicit<Item> direct{item};
    static_assert(std::is_same_v<decltype(Explicit{item}), Explicit<Item>>);
    // Would be Swapped<Other, Item>.
    Swapped<Item, Other> swapped{item, other};
  }

  template <class T> struct Listed
  {
    Listed(T) {}
  };
  Listed(std::initializer_list<Item>) -> Listed<Other>;
  // Braces would select the guide.
  Listed<Item> listed{Item{}};
  static_assert(std::is_same_v<decltype(Listed{Item{}}), Listed<Other>>);
  // warn: consider using CTAD
  Listed<Item> parenthesized((Item{}));

  // libc++ adds such a guide to its class templates. It accepts no arguments.
  template <class T> struct Tagged
  {
    Tagged(T) {}
  };
  template <class... Tags> Tagged(typename Tags::allow_ctad...) -> Tagged<Tags...>;
  // warn: consider using CTAD
  Tagged<Item> tagged{Item{}};
  static_assert(std::is_same_v<decltype(Tagged{Item{}}), Tagged<Item>>);

  template <class T> struct Later
  {
    Later(std::initializer_list<Item>) {}
  };
  Later<Item> later{Item{}, Item{}};
  template <class T> Later(std::initializer_list<T>) -> Later<T>;

  // Clang would also consider the guide that is not declared yet, so the check does not ask.
  template <class T> struct Early
  {
    Early(T) {}
  };
  Early<Item> early{Item{}};
  Early(SpecialItem) -> Early<Item>;

  template <class T> struct Element
  {
    Element(std::initializer_list<Item>) {}
  };
  template <class T> Element(std::initializer_list<T>) -> Element<T>;
  // An element converts to the type that the better guide names.
  Element(std::initializer_list<Item>) -> Element<Other>;
  Element<Item> element{Item{}, Item{}};
  static_assert(std::is_same_v<decltype(Element{Item{}, Item{}}), Element<Other>>);

  template <class T> struct Wrapped
  {
  };
  template <class T, class U> struct Repeating
  {
    Repeating(U, Wrapped<T>) {}
    Repeating(Other, Other) {}
  };
  template <class T> Repeating(T, T) -> Repeating<Item, Other>;
  // (T, T) cannot stand for (U, Wrapped<T>), so neither is more specialized, and the guide wins.
  Repeating<Item, Wrapped<Item>> repeating{Wrapped<Item>{}, Wrapped<Item>{}};
  template <class T> concept CanDeduceRepeating = requires(T value) { Repeating{value, value}; };
  static_assert(!CanDeduceRepeating<Wrapped<Item>>);

  template <class T, class U> struct Separate
  {
    Separate(U, Wrapped<T>) {}
  };
  template <class T, class U> Separate(T, U) -> Separate<Item, Other>;
  // (T, U) accepts everything that (U, Wrapped<T>) accepts.
  // warn: consider using CTAD
  Separate<Item, Wrapped<Item>> separate{Wrapped<Item>{}, Wrapped<Item>{}};
  static_assert(std::is_same_v<decltype(Separate{Wrapped<Item>{}, Wrapped<Item>{}}), Separate<Item, Wrapped<Item>>>);

  struct Special : Item
  {
  };
  struct FromItem
  {
    FromItem(Item) {}
  };
  template <class T> struct Lvalue
  {
    Lvalue(T&) {}
  };
  template <class T> Lvalue(T&&) -> Lvalue<Item>;
  template <class T = Item> struct Copying
  {
    Copying(T&) {}
    template <class U> Copying(U) {}
  };
  template <class T> Copying(T&&) -> Copying<Item>;
  template <class T> struct Constant
  {
    Constant(T const&) {}
  };
  template <class T> Constant(T&) -> Constant<Other>;
  template <class T = Item> struct Unnamed
  {
    template <class U> Unnamed(U const&) {}
  };
  template <class T> Unnamed(T&) -> Unnamed<Other>;
  template <class T> struct Converting
  {
    Converting(T&, FromItem) {}
  };
  template <class T> Converting(T const&, Item) -> Converting<T>;

  void runReferences(Item item, Item const constant, Special special)
  {
    // T& is more specialized than T&&.
    // warn: consider using CTAD
    Lvalue<Special> lvalue{special};
    static_assert(std::is_same_v<decltype(Lvalue{special}), Lvalue<Special>>);
    Copying<Item> copying{special};
    // T const& is more specialized than T&.
    // warn: consider using CTAD
    Constant<Item> qualified{constant};
    static_assert(std::is_same_v<decltype(Constant{constant}), Constant<Item>>);
    // GCC also selects the constructor here, but Clang selects the guide, because no parameter names T.
    Unnamed<Item> unnamed{constant};
    // The constructor is better for the first argument, and the guide for the second.
    Converting<Item> converting{item, special};
  }
  template <class T, class U> concept CanDeduceConverting = requires(T value, U other) { Converting{value, other}; };
  static_assert(!CanDeduceConverting<Item, Special>);
  static_assert(CanDeduceConverting<Item, FromItem>);
} // namespace guides

template <class T> struct Shell
{
  Shell(T) {}
};
// The parameter supplies a qualifier or a reference that the explicit argument also spells.
template <class T> struct ConstElement
{
  ConstElement(Shell<T const> const&) {}
};
template <class T> struct ReferenceElement
{
  ReferenceElement(Shell<T&> const&) {}
};
template <class T> struct ArrayElement
{
  ArrayElement(T const (&)[2]) {}
};
void suppliedQualifiers(Shell<Item const> const& constant, Shell<Item&> const& reference, Item const (&items)[2])
{
  ConstElement<Item const> doubled{constant};
  ReferenceElement<Item&> collapsed{reference};
  ArrayElement<Item const> elements{items};
  static_assert(std::is_same_v<decltype(ConstElement{constant}), ConstElement<Item>>);
  static_assert(std::is_same_v<decltype(ReferenceElement{reference}), ReferenceElement<Item>>);
  static_assert(std::is_same_v<decltype(ArrayElement{items}), ArrayElement<Item>>);
  // warn: consider using CTAD
  ConstElement<Item> plain{constant};
  // warn: consider using CTAD
  ReferenceElement<Item> bare{reference};
  // warn: consider using CTAD
  ArrayElement<Item> array{items};
}

// Deduction through an alias ignores no qualifiers.
template <class T> using ConstShell = Shell<T> const;
void qualifiedAlias(Item item)
{
  ConstShell<Item> shell{item};
}

// Only the constructor from two elements has a deduction guide.
void pairs(Item item, std::array<Item, 2> const& items)
{
  std::pair<Item, Item> piecewise{std::piecewise_construct, std::forward_as_tuple(item), std::forward_as_tuple(item)};
#ifdef __cpp_lib_tuple_like
  std::pair<Item, Item> converted{items};
#endif
}

void unnamedTypes()
{
  // warn at std::array: CTAD deduces primitive template arguments for 'std::array<int, 2>'; spell the template arguments
  auto* allocated = new std::array{1, 2};
  struct
  {
    int value;
  } unnamed{1};
  auto withUnnamed = std::pair{unnamed, 1};
  auto withPointer = std::pair{&unnamed, 1};
  typedef struct
  {
    int value;
  } Named;
  // warn: CTAD deduces primitive template arguments
  auto withNamed = std::pair{Named{1}, 1};
}

// The guides of the library, for example from iterators, can deduce what a constructor alone does not.
void libraryGuides(std::vector<Item> const& items, std::optional<Item> const& maybe, Item* first, std::size_t size)
{
  // warn: consider using CTAD
  std::vector<Item> range(items.begin(), items.end());
  static_assert(std::is_same_v<decltype(std::vector(items.begin(), items.end())), decltype(range)>);
  // warn: consider using CTAD
  std::span<Item> view(first, size);
  static_assert(std::is_same_v<decltype(std::span(first, size)), decltype(view)>);
  // warn: consider using CTAD
  std::optional<Item> wrapped(items[0]);
  static_assert(std::is_same_v<decltype(std::optional(items[0])), decltype(wrapped)>);
  // Deduction would copy the optional.
  std::optional<std::optional<Item>> twice(maybe);
  static_assert(std::is_same_v<decltype(std::optional(maybe)), std::optional<Item>>);
  // It would add const to the elements.
  std::span<Item const> read(first, size);
  static_assert(std::is_same_v<decltype(std::span(first, size)), std::span<Item>>);
  // The library does not tell a pointer to an array from a pointer to an object.
  std::unique_ptr<Item> owner(first);
}

template <class T, std::size_t Size> struct Fixed
{
  Fixed(T const (&)[Size]) {}
  Fixed(T const&) {}
};
template <class T> struct Traced
{
  Traced(T) {}
};
template <class T> struct Traced<T*>
{
  Traced(T*) {}
  Traced(T*, int) {}
};
template <> struct Traced<SpecialItem>
{
  Traced(SpecialItem) {}
};
template <class T> using FixedPair = Fixed<T, 2>;

void otherArguments(Item (&two)[2], SpecialItem special)
{
  // warn: consider using CTAD
  Fixed<Item, 2> fixed(two);
  static_assert(std::is_same_v<decltype(Fixed(two)), decltype(fixed)>);
  Fixed<Item, 2> single(two[0]);
  // The guides come from the primary template, the constructor from the specialization.
  // warn: consider using CTAD
  Traced<Item*> partial(two + 0);
  static_assert(std::is_same_v<decltype(Traced(two + 0)), decltype(partial)>);
  Traced<Item*> numbered(two, 1);
  // warn: consider using CTAD
  Traced<SpecialItem> complete(special);
  static_assert(std::is_same_v<decltype(Traced(special)), decltype(complete)>);
  // warn: consider using CTAD
  FixedPair<Item> alias(two);
  static_assert(std::is_same_v<decltype(FixedPair(two)), decltype(alias)>);
}
