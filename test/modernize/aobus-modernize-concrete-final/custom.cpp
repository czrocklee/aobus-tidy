// SPDX-License-Identifier: MIT
// option: InterfacePrefix=Api
// option: BaseSuffix=Parent

#include <cstddef>
#include <memory>
#include <type_traits>
#include <vector>

class Host
{
  // warn at Internal: concrete struct 'Internal' should be marked 'final'
  struct Internal
  {
    int value;
  };

public:
  struct Exposed
  {
    int value;
  };
};

struct PublicType
{
  int value;
};
namespace
{
  union Value
  {
    int number;
    float fraction;
  };
  // warn at Apiary: concrete struct 'Apiary' should be marked 'final'
  struct Apiary
  {
    int bees;
  };
  // warn: concrete struct 'WorkerBase' should be marked 'final'
  struct WorkerBase
  {
    int value;
  };
  struct WorkerParent
  {
    int value;
  };
  struct ApiWorker
  {
    int value;
  };
  struct Worker final
  {
  };
  struct ExtensionPoint
  {
  protected:
    ExtensionPoint() = default;
    int value;
  };
  struct Polymorphic
  {
    virtual ~Polymorphic() = default;
  };
} // namespace

// A final class cannot be a base class.
template <class T> struct Mixin : T
{
};
template <class T> class Counted
{
};
class Registry
{
  struct Entry
  {
    int key;
  };
  struct Named : Entry
  {
  };
  struct Policy
  {
    int limit;
  };
  using Alias = Policy;
  struct Limited : private Alias
  {
  };
  struct Trait
  {
    int bits;
  };
  Mixin<Trait> trait;
};
template <class T> class Table
{
  struct Row
  {
    int index;
  };
  struct Header : Row
  {
  };
  // warn: concrete struct 'Cell' should be marked 'final'
  struct Cell
  {
    T value;
  };
};
Table<int> table;

namespace
{
  struct Later
  {
    int value;
  };
  void local()
  {
    struct Derived : Later
    {
    };
  }

  // The code depends on the answer.
  struct Queried
  {
    int value;
  };
  static_assert(!__is_final(Queried));
  struct Trait
  {
    int value;
  };
  static_assert(!std::is_final_v<Trait> && !std::is_final<Trait>::value);

  // An empty class can take no space in a template that does not find 'final'.
  struct Release
  {
    void operator()(int* value) const;
  };
  static_assert(sizeof(std::unique_ptr<int, Release>) == sizeof(int*));
  struct ReleaseFinal final
  {
    void operator()(int* value) const;
  };
  static_assert(sizeof(std::unique_ptr<int, ReleaseFinal>) > sizeof(int*));
  // warn: concrete struct 'Deleter' should be marked 'final'
  struct Deleter
  {
    void operator()(int* value) const;
    int count;
  };
  // Storing the deleter by value can make the library query is_final_v<Deleter>.
  Deleter deleter{};
  std::unique_ptr<int, Deleter&> owner{nullptr, deleter};
  // warn: concrete class 'Element' should be marked 'final'
  class Element
  {
    int value;
  };
  std::vector<Element> elements;
} // namespace

// A concept does not record its answer for each type.
#if __cplusplus >= 202002L
template <class T> concept Extensible = !__is_final(T);
template <class T> concept ExtensibleValue = Extensible<T> && sizeof(T) != 0;
template <ExtensibleValue T> void extend(T const& value) {}
template <class T> requires ExtensibleValue<T> struct Extension
{
};
namespace
{
  struct Checked
  {
    int value;
  };
  static_assert(ExtensibleValue<Checked>);
  struct Passed
  {
    int value;
  };
  struct Stored
  {
    int value;
  };
  void useConcepts(Passed const& passed)
  {
    extend(passed);
    Extension<Stored> extension;
  }
  // warn: concrete struct 'Unchecked' should be marked 'final'
  struct Unchecked
  {
    int value;
  };
} // namespace
#endif

// A dependent name can be a base class once the template is instantiated.
template <class T> struct FromInner;
template <class T> struct FromInnerTemplate;
template <class T> class Provider
{
  struct Inner
  {
    T value;
  };
  template <class U> struct InnerTemplate
  {
    U value;
  };
  // warn: concrete struct 'Unnamed' should be marked 'final'
  struct Unnamed
  {
    T value;
  };
  friend struct FromInner<T>;
  friend struct FromInnerTemplate<T>;
};
template <class T> struct FromInner : Provider<T>::Inner
{
};
template <class T> struct FromInnerTemplate : Provider<T>::template InnerTemplate<int>
{
};
