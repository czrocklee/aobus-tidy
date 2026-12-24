// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include <cstdint>
#include <system_error>
#include <type_traits>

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

// warn: bool function 'load'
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
  // warn: bool function 'VisitCache'
  bool VisitCache(clang::Decl*);
};
Visitor<int> first;
Visitor<double> second;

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
