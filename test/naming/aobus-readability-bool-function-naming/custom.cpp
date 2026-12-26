// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors
// option: Prefixes=will;does
// option: AllowedNames=ready;empty

#include <coroutine>
#include <cstdint>
#include <string>
#include <system_error>
#include <type_traits>

struct Awaiter
{
  bool await_ready();
  template <class Promise> bool await_suspend(std::coroutine_handle<Promise>);
  void await_resume();
  // warn at await_ready: bool function 'await_ready'
  bool await_ready(int);
  // warn at await_suspend: bool function 'await_suspend'
  bool await_suspend(int);
  // warn: bool function 'await_resume'
  bool await_resume(int);
};

struct GenericAwaiter
{
  bool await_ready();
  bool await_suspend(auto handle);
  void await_resume();
};

bool ready();
bool willRead();
bool DoesRead();
bool does_read();
bool will();
bool will2D();
// warn: bool function 'willow' must use a configured predicate prefix
bool willow();
// warn: bool function 'readyNow' must use a configured predicate prefix
bool readyNow();
// warn: bool function 'isOpen' must use a configured predicate prefix
bool isOpen();
// warn: bool function 'allowsAccess' must use a configured predicate prefix
bool allowsAccess();
// warn: bool function 'mustRetry' must use a configured predicate prefix
bool mustRetry();

#define DECLARE_BOOL(name) bool name();
// warn: bool function 'macroPredicate'
DECLARE_BOOL(macroPredicate)
DECLARE_BOOL(willRun)
#undef DECLARE_BOOL

using Boolean = bool;
// warn: bool function 'aliased'
Boolean aliased();
// warn: bool function 'trailing'
auto trailing() -> Boolean;
bool const& reference();
template <class T> struct Wrapper
{
};
Wrapper<bool> wrapped();
auto predicate = [] { return true; };

// A later definition establishes the contract, but report only the first declaration.
// warn: bool function 'open'
auto open();
auto open()
{
  return true;
}

// warn: bool function 'explicitValue'
template <class T> bool explicitValue(T);
// warn: bool function 'uninstantiated'
template <class T> auto uninstantiated(T)
{
  return true;
}

// warn: bool function 'declared'
template <class T> auto declared(T);
template <class T> auto declared(T value)
{
  auto unrelated = [] { return 1; };
  struct Local
  {
    int read() { return 1; }
  };
  return static_cast<bool>(value);
}

template <class T> auto convert(T value)
{
  auto unrelated = [] { return true; };
  return value;
}

template <class T> auto& borrow(T& value)
{
  return value;
}

template <class T> auto nestedOnly(T)
{
  auto unrelated = [] { return true; };
}

template <class Callable> auto invoke(Callable callable)
{
  return callable();
}

template <class T> auto mixed(T value)
{
  if constexpr (std::is_same_v<T, bool>)
    return true;
  else
    return value;
}

// warn: bool function 'allBranches'
template <class T> auto allBranches(T value)
{
  if constexpr (std::is_same_v<T, bool>)
    return false;
  else
    return static_cast<bool>(value);
}

namespace api
{
  bool willAccept(int);
  bool willAccept(double);
  bool willChoose(int);
  int willChoose(double);
} // namespace api

// warn: bool function 'knownCall'
template <class T> auto knownCall(T value)
{
  return api::willAccept(value);
}

template <class T> auto mixedCall(T value)
{
  return api::willChoose(value);
}

namespace custom
{
  struct Token
  {
  };
  int willAccept(Token);
  int operator==(Token, Token);
} // namespace custom

template <class T> auto openLookup(T value)
{
  using api::willAccept;
  return willAccept(value);
}

template <class T> auto comparison(T value)
{
  return value == value;
}

template <class T> struct Payload
{
  T value;
  auto copy() const { return value; }
  // warn: bool function 'evaluate'
  auto evaluate() const;
  T load() const { return value; }
};

template <class T> auto Payload<T>::evaluate() const
{
  return static_cast<bool>(value);
}

template <> bool Payload<bool>::load() const
{
  return true;
}

// Both instantiation orders and a bool-only use must leave dependent contracts alone.
static_assert(std::is_same_v<decltype(convert(true)), bool>);
static_assert(std::is_same_v<decltype(invoke([] { return true; })), bool>);
static_assert(std::is_same_v<decltype(invoke([] { return 1; })), int>);
static_assert(std::is_same_v<decltype(mixed(1)), int>);
static_assert(std::is_same_v<decltype(mixed(true)), bool>);
static_assert(std::is_same_v<decltype(mixedCall(1)), bool>);
static_assert(std::is_same_v<decltype(mixedCall(1.0)), int>);
static_assert(std::is_same_v<decltype(openLookup(1)), bool>);
static_assert(std::is_same_v<decltype(openLookup(custom::Token{})), int>);
static_assert(std::is_same_v<decltype(comparison(true)), bool>);
static_assert(std::is_same_v<decltype(comparison(custom::Token{})), int>);

void instantiate()
{
  bool flag = false;
  borrow(flag);
  nestedOnly(flag);
  declared(true);
  declared(1);
  allBranches(true);
  allBranches(1);
  knownCall(1);
  knownCall(1.0);
  Payload<bool>{}.copy();
  Payload<int>{}.copy();
  Payload<bool>{}.evaluate();
  Payload<int>{}.evaluate();
}

struct Base
{
  // warn: bool function 'process'
  virtual bool process() const = 0;
};
struct Derived : Base
{
  // warn: bool function 'process'
  bool process() const override;
};

struct Category : std::error_category
{
  bool equivalent(int, std::error_condition const&) const noexcept override;
  // warn: bool function 'equivalent'
  bool equivalent(int) const;
};
struct Subcategory : Category
{
  bool equivalent(int, std::error_condition const&) const noexcept override;
};

// The stand-in itself is project code. Only matching visitor customizations are exempt.
namespace clang
{
  struct Decl;
  struct Stmt;
  template <class Derived> struct RecursiveASTVisitor
  {
    // warn: bool function 'VisitDecl'
    bool VisitDecl(Decl*);
    // warn: bool function 'TraverseDecl'
    bool TraverseDecl(Decl*, int = 0);
    // warn: bool function 'WalkUpFromDecl'
    bool WalkUpFromDecl(Decl*);
    // warn: bool function 'dataTraverseStmtPre'
    bool dataTraverseStmtPre(Stmt*);
  };
} // namespace clang

template <class T> struct Visitor : clang::RecursiveASTVisitor<Visitor<T>>
{
  bool VisitDecl(clang::Decl*);
  bool TraverseDecl(clang::Decl*);
  bool WalkUpFromDecl(clang::Decl*);
  bool dataTraverseStmtPre(clang::Stmt*);
  // warn: bool function 'VisitDecl'
  bool VisitDecl(int);
  // warn: bool function 'TraverseDecl'
  bool TraverseDecl(clang::Decl*) const;
  // warn: bool function 'VisitDecl'
  bool VisitDecl(clang::Decl*) volatile;
  // warn: bool function 'VisitCache'
  bool VisitCache(clang::Decl*);
};
Visitor<int> first;
Visitor<double> second;

template <class T> struct Outer
{
  struct Base;
  struct Derived : Base
  {
    // warn: bool function 'VisitDecl'
    bool VisitDecl(clang::Decl*);
    // warn: bool function 'MoveNext'
    bool MoveNext();
  };
};

struct Unrelated
{
  // warn: bool function 'VisitDecl'
  bool VisitDecl(clang::Decl*);
};

namespace winrt
{
  namespace Windows::Foundation::Collections
  {
    template <class T> struct IIterator;
    template <class T> struct IVectorView;
    template <class T> struct IVector;
    template <class K, class V> struct IMap;
  } // namespace Windows::Foundation::Collections
  template <class Derived, class... Interfaces> struct implements
  {
  };
} // namespace winrt

struct Element
{
};
using Iterator = winrt::Windows::Foundation::Collections::IIterator<int>;
using View = winrt::Windows::Foundation::Collections::IVectorView<Element>;
struct Collection : winrt::implements<Collection, Iterator, View>
{
  bool HasCurrent() const;
  bool MoveNext();
  // warn: bool function 'MoveNext'
  bool MoveNext(int);
  bool IndexOf(Element const&, std::uint32_t&) const;
  // warn: bool function 'IndexOf'
  bool IndexOf(int, std::uint32_t&) const;
  // warn: bool function 'IndexOf'
  bool IndexOf(Element const&, int&) const;
};
struct Lookalike : winrt::implements<Lookalike, View>
{
  // warn: bool function 'MoveNext'
  bool MoveNext();
};

// The library calls these functions by name.
struct CaseInsensitive : std::char_traits<char>
{
  static bool eq(char, char);
  static constexpr bool lt(char, char) noexcept { return false; }
  // warn: bool function 'eq'
  static bool eq(char);
  // warn: bool function 'gt'
  static bool gt(char, char);
};
template <class Char> struct GenericTraits : std::char_traits<Char>
{
  static bool eq(Char, Char);
};
template <class Char> struct OwnTraits
{
  using char_type = Char;
  using int_type = int;
  static bool lt(char_type const&, char_type const&);
  static bool eq_int_type(int_type, int_type);
};
struct Arithmetic
{
  // warn: bool function 'lt'
  static bool lt(int, int);
  // warn: bool function 'eq'
  bool eq(int, int) const;
};

// The base class, or the primary template, chose the name.
template <class T> struct Stage : T
{
  bool run() override;
  bool stop() final;
  // warn: bool function 'reset'
  virtual bool reset();
};
struct Source
{
  // warn: bool function 'run'
  virtual bool run();
  // warn: bool function 'stop'
  virtual bool stop();
};
template struct Stage<Source>;
struct Final
{
  // warn: bool function 'close'
  virtual bool close() final;
};

template <class T> struct Codec
{
  static T decode();
};
template <> struct Codec<bool>
{
  static bool decode();
  // warn: bool function 'flush'
  static bool flush();
};
template <class T> struct Codec<T*>
{
  static bool decode();
};
template <class T> T parse(int);
template <> bool parse(int);
// warn: bool function 'scan'
template <class T> bool scan(T);
template <> bool scan(int);

using Map = winrt::Windows::Foundation::Collections::IMap<Element, int>;
using List = winrt::Windows::Foundation::Collections::IVector<Element>;
struct Dictionary : winrt::implements<Dictionary, Map, List>
{
  bool Insert(Element const&, int);
  bool HasKey(Element const&) const;
  bool IndexOf(Element, std::uint32_t&) const;
  // warn: bool function 'Insert'
  bool Insert(Element const&);
  // warn: bool function 'HasKey'
  bool HasKey(int) const;
};
template <class T> struct Vector
  : winrt::implements<Vector<T>, winrt::Windows::Foundation::Collections::IVectorView<T>,
                      winrt::Windows::Foundation::Collections::IIterator<T>>
{
  bool IndexOf(T const&, std::uint32_t&) const;
  bool MoveNext();
  // warn: bool function 'IndexOf'
  bool IndexOf(int, std::uint32_t&) const;
};

// A template parameter as a base can declare any function. Its instantiations show which one that is.
template <class Base> struct Uninstantiated : Base
{
  bool equivalent(int) const;
  // warn: bool function 'shared'
  static bool shared();
  // warn: bool function 'generic'
  template <class T> bool generic(T) const;
};
template <class Base> struct CategoryMixin : Base
{
  bool equivalent(int, std::error_condition const&) const noexcept { return false; }
  // warn: bool function 'other'
  bool other() const { return false; }
};
static_assert(sizeof(CategoryMixin<std::error_category>) != 0);
struct Plain
{
  // warn: bool function 'drawn'
  virtual bool drawn() const;
};
template <class Base> struct Drawing : Base
{
  // warn: bool function 'drawn'
  bool drawn() const;
};
Drawing<Plain> drawing;
template <class T> struct Known
{
  // warn: bool function 'known'
  virtual bool known();
};
template <class T> struct DerivedFromKnown : Known<T>
{
  // warn: bool function 'known'
  bool known();
  // warn: bool function 'unrelated'
  bool unrelated();
};

// Visiting the same base on two different paths does not make it unknown.
template <class T> struct Left : Known<T> {};
template <class T> struct Right : Known<T> {};
template <class T> struct Diamond : Left<T>, Right<T>
{
  // warn: bool function 'drawn'
  bool drawn();
};

// co_await converts the handle for the parameter.
struct AnyHandle
{
  template <class Promise> AnyHandle(std::coroutine_handle<Promise>);
};
struct ErasedHandle
{
  ErasedHandle(std::coroutine_handle<>);
};
struct Number
{
  Number(int);
};
struct ConvertingAwaiter
{
  bool await_suspend(AnyHandle) const noexcept;
  bool await_suspend(ErasedHandle const&) const noexcept;
  // warn: bool function 'await_suspend'
  bool await_suspend(Number) const noexcept;
};

// Structured bindings also call get with an explicit object parameter.
#if __cpp_explicit_this_parameter >= 202110L
struct Bindable
{
  template <int I> bool get(this Bindable const& self);
  // warn: bool function 'get'
  template <int I> bool get(this Bindable const& self, int);
};
#endif

// Only the declaration of the primary template is visible here. Its users can expect any member.
template <class T> struct Customization;
template <> struct Customization<int>
{
  static bool check();
};
template <class T> struct Customization<T*>
{
  // warn: bool function 'check'
  static bool check();
};

// A plug-in interface keeps its symbols. AllowedNames can list them.
// warn: bool function 'plugin_init'
extern "C" bool plugin_init();
