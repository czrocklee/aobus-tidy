// SPDX-License-Identifier: MIT

#include <functional>
#include <initializer_list>
#include <type_traits>
#include <utility>

struct Item
{
};
namespace net
{
  template <class T> struct Box
  {
    explicit Box(T) {}
  };
} // namespace net
// warn: consider using CTAD
net::Box<Item> candidate{Item{}};
net::Box good{Item{}};

template <class T> using Message = std::pair<unsigned, T>;
template <class T, class Index = unsigned> struct Slot
{
  Slot(T);
  Slot(T, Index);
};

// Writing Message<Item> or Slot<Item> does not make the unsigned type visible.
Message message{42u, Item{}};
Slot entry{Item{}};
// warn: CTAD deduces primitive template arguments
std::pair pair{42u, Item{}};
// warn: CTAD deduces primitive template arguments
Message number{42u, 1};
// warn: CTAD deduces primitive template arguments
Slot another{42u};
// The constructor deduces Index even though it equals the default.
// warn: CTAD deduces primitive template arguments
Slot indexed{Item{}, 42u};

auto* ptrDefault = new Slot{Item{}};
// warn at Slot: CTAD deduces primitive template arguments
auto* ptrIndexed = new Slot{Item{}, 42u};
// warn at Slot: CTAD deduces primitive template arguments
auto* ptrLong = new Slot{Item{}, 42L};

// The guide leaves T at its default even though the selected constructor takes T.
template <class T = unsigned> struct Guided
{
  Guided(T);
};
Guided(int) -> Guided<>;
Guided fixed(1);
auto* ptrFixed = new Guided(1);
auto temporary = Guided(1);
static_assert(std::is_same_v<decltype(fixed), Guided<unsigned>>);
// warn at Guided: CTAD deduces primitive template arguments
auto* ptrInferred = new Guided(1u);
static_assert(std::is_same_v<decltype(ptrInferred), Guided<unsigned>*>);

// Even an argument of the default type can select a guide that omits the parameter.
template <class T, class N = unsigned> struct Tagged
{
  Tagged(T, N);
};
template <class T> Tagged(T, unsigned) -> Tagged<T>;
auto* ptrTagged = new Tagged(Item{}, 1u);
static_assert(std::is_same_v<decltype(ptrTagged), Tagged<Item, unsigned>*>);

template <class T = int> struct Element
{
  Element(T* = nullptr);
};
int data;
Element noInput;
Element emptyInput({});
// warn: CTAD deduces primitive template arguments
Element fromPointer(&data);
// warn at Element: CTAD deduces primitive template arguments
auto* ptrFromPointer = new Element(&data);
static_assert(std::is_same_v<decltype(ptrFromPointer), Element<int>*>);

namespace guides
{
  template <class T = int> struct Fixed { explicit Fixed(T*); };
  Fixed(decltype(nullptr)) -> Fixed<int>;
  Fixed fixed(nullptr);
  auto* fixedNew = new Fixed(nullptr);
  // warn: CTAD deduces primitive template arguments
  Fixed fromInt(&data);
  using Count = long;
  struct Handle { operator long*() const; };
  Fixed(Handle) -> Fixed<Count>;
  Fixed fixedLong(Handle{});
  static_assert(std::is_same_v<decltype(fixedLong), Fixed<long>>);

  template<class T = int> struct FromValue { FromValue(T); };
  template<class U = int> FromValue(U) -> FromValue<U>;
  // warn: CTAD deduces primitive template arguments
  FromValue fromValue(1);

  template<class T> struct Identity { using type = T; };
  template<class T = int> struct ThroughAlias { ThroughAlias(T); };
  template<class U> ThroughAlias(U) -> ThroughAlias<typename Identity<U>::type>;
  // warn: CTAD deduces primitive template arguments
  ThroughAlias throughAlias(1);
  // warn: CTAD deduces primitive template arguments
  ThroughAlias throughAliasLong(1L);
  static_assert(std::is_same_v<decltype(throughAliasLong), ThroughAlias<long>>);

  template <class T = int> struct FromList { explicit FromList(T); };
  template <class U> FromList(std::initializer_list<U>) -> FromList<U>;
  // warn: CTAD deduces primitive template arguments
  FromList fromList({1});
  // warn at FromList: CTAD deduces primitive template arguments
  auto* fromListNew = new FromList({1});
  static_assert(std::is_same_v<decltype(fixedNew), Fixed<int>*> &&
                std::is_same_v<decltype(fromListNew), FromList<int>*>);

  template<class T = int> struct Nested { Nested(net::Box<T>); };
  // warn: CTAD deduces primitive template arguments
  Nested nested{net::Box<int>{42}};
  template<class T = int> struct Sequence { Sequence(std::initializer_list<T>); };
  // warn: CTAD deduces primitive template arguments
  Sequence sequence{1, 2};
  Sequence empty{};
  Sequence emptyElement{{}};
  Sequence nestedList{{1L}};
  // warn: CTAD deduces primitive template arguments
  Sequence hasTypedElement{{}, 1L};
  static_assert(std::is_same_v<decltype(nestedList), Sequence<int>>);
  static_assert(std::is_same_v<decltype(hasTypedElement), Sequence<long>>);
  template<class T = int> struct ArrayRef { ArrayRef(T (&)[2]); };
  int values[2];
  // warn: CTAD deduces primitive template arguments
  ArrayRef arrayRef{values};

  struct Base {};
  struct Child : Base {};
  struct Derived : net::Box<Base> {};
  Derived::Box<Child> value{Child{}};
  static_assert(std::is_same_v<decltype(value), net::Box<Child>>);
}

void recursive()
{
  std::function<int(int)> factorial = [&](int n) -> int { return n ? n * factorial(n - 1) : 1; };
  // warn: consider using CTAD
  std::function<int(int)> other = [&](int n) -> int { return factorial(n); };
}
