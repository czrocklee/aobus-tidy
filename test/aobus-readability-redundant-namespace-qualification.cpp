// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include <type_traits>

namespace lib
{
  struct State
  {
  };
  namespace detail
  {
    struct Token
    {
    };
  } // namespace detail
} // namespace lib

namespace lib
{
  // warn: redundant namespace qualification 'lib::'
  lib::State local;
  ::lib::State absolute;
  State current;
  // warn: redundant namespace qualification 'lib::'
  lib::detail::Token partial;
  detail::Token required;
} // namespace lib

namespace lib::detail
{
  // warn: redundant namespace qualification 'lib::detail::'
  lib::detail::Token complete;
  // warn: redundant namespace qualification 'lib::'
  lib::State parent;
} // namespace lib::detail
lib::State other;

namespace lookup
{
  namespace nested::overloads
  {
    constexpr int pick(int)
    {
      return 1;
    }
  } // namespace nested::overloads
  using namespace nested;
  constexpr int pick(long)
  {
    return 2;
  }
  // warn: redundant namespace qualification 'lookup::'
  static_assert(lookup::pick(0) == pick(0));
  namespace nested
  {
    using namespace overloads;
  } // namespace nested
} // namespace lookup

namespace lookup
{
  // Unqualified lookup follows the transitive directive from the earlier namespace block.
  static_assert(lookup::pick(0) == 2 && pick(0) == 1);
} // namespace lookup

namespace versioned
{
  namespace nested
  {
    constexpr int pick(int)
    {
      return 1;
    }
  } // namespace nested
  constexpr int pick(long)
  {
    return 2;
  }
  // warn: redundant namespace qualification 'versioned::'
  static_assert(versioned::pick(0) == pick(0));
  inline namespace version
  {
    using namespace nested;
  } // namespace version
  static_assert(versioned::pick(0) == 2 && pick(0) == 1);
} // namespace versioned

namespace types
{
  struct Outer
  {
    struct Inner
    {
      int value;
    };
    static constexpr int id() { return 11; }
  };
  using Alias = Outer;
  template <class T> struct Holder : Outer
  {
  };
  namespace exports
  {
    using Result = int;
  } // namespace exports
  namespace api = exports;
} // namespace types

namespace foreign
{
  struct Different
  {
    using Inner = int;
    static constexpr int id() { return 22; }
  };
  using Result = char;
} // namespace foreign

namespace types::visible
{
  // warn: redundant namespace qualification 'types::'
  using Selected = types::Outer::Inner;
  // warn: redundant namespace qualification 'types::'
  static_assert(types::Outer::id() == 11);
  // warn: redundant namespace qualification 'types::'
  using FromAlias = types::Alias::Inner;
  // warn: redundant namespace qualification 'types::'
  using FromTemplate = types::Holder<int>::Inner;
  // warn: redundant namespace qualification 'types::'
  using FromNamespace = types::api::Result;
} // namespace types::visible

namespace types::shadowed
{
  using Outer = foreign::Different;
  template <class T> struct Holder : foreign::Different
  {
  };
  namespace api = foreign;
} // namespace types::shadowed

namespace types::shadowed
{
  // Test the first name left after removal, not the leaf declaration.
  using Selected = types::Outer::Inner;
  static_assert(types::Outer::id() == 11 && Outer::id() == 22);
  using FromTemplate = types::Holder<int>::Inner;
  using FromNamespace = types::api::Result;
  static_assert(!std::is_same_v<Selected, Outer::Inner>);
  static_assert(!std::is_same_v<FromTemplate, Holder<int>::Inner>);
  static_assert(!std::is_same_v<FromNamespace, api::Result>);
} // namespace types::shadowed

namespace types::aliasOnly
{
  using Alias = foreign::Different;
  using Selected = types::Alias::Inner;
  static_assert(!std::is_same_v<Selected, Alias::Inner>);
} // namespace types::aliasOnly

namespace imported
{
  using types::Alias;
  using types::Holder;
  using types::Outer;
} // namespace imported

#define IMPORTED_TYPE imported::Outer
#define IMPORTED_PREFIX imported
namespace imported::client
{
  // warn: redundant namespace qualification 'imported::'
  imported::Outer record;
  IMPORTED_TYPE wholeMacro;
  IMPORTED_PREFIX::Outer prefixMacro;
  // warn: redundant namespace qualification 'imported::'
  imported::Alias alias;
  template <class T> struct Generic
  {
    // warn: redundant namespace qualification 'imported::'
    typename imported::Holder<T>::Inner dependent;
  };

  template <class T> struct Host
  {
    static constexpr int read();
  };
  // The outer template parameter was renamed in the definition.
  template <class Outer> constexpr int Host<Outer>::read()
  {
    imported::Outer value;
    return decltype(value)::id();
  }
  static_assert(Host<foreign::Different>::read() == 11);
} // namespace imported::client
#undef IMPORTED_PREFIX
#undef IMPORTED_TYPE

namespace imported::shadowed
{
  using Alias = foreign::Different;
  imported::Alias alias;
  static_assert(!std::is_same_v<decltype(alias), Alias>);
} // namespace imported::shadowed

namespace types::constraints
{
  template <class Outer>
  concept Shadowed = requires {
    typename types::Outer::Inner;
    requires std::is_class_v<typename types::Outer::Inner>;
  };
  template <class T>
  concept Visible = requires {
    // warn: redundant namespace qualification 'types::'
    typename types::Outer::Inner;
    // warn: redundant namespace qualification 'types::'
    requires std::is_class_v<typename types::Outer::Inner>;
  };
  static_assert(Shadowed<foreign::Different> && Visible<foreign::Different>);

  template <class Outer, class Selected = types::Outer::Inner> using HiddenDefault = Selected;
  // warn: redundant namespace qualification 'types::'
  template <class T, class Selected = types::Outer::Inner> using VisibleDefault = Selected;
  static_assert(std::is_same_v<HiddenDefault<foreign::Different>, VisibleDefault<foreign::Different>>);

  template <class Outer>
  constexpr auto hiddenLambda = []<class Selected = types::Outer::Inner>() { return Selected{}; };
  template <class T>
  // warn: redundant namespace qualification 'types::'
  constexpr auto visibleLambda = []<class Selected = types::Outer::Inner>() { return Selected{}; };
  static_assert(std::is_same_v<decltype(hiddenLambda<foreign::Different>()),
                               decltype(visibleLambda<foreign::Different>())>);

  template <class Outer>
    requires(types::Outer::id() == 11)
  constexpr int leading()
  {
    return 11;
  }
  template <class Outer>
  constexpr int trailing()
    requires(types::Outer::id() == 11)
  {
    return 11;
  }
  static_assert(leading<foreign::Different>() == 11 && trailing<foreign::Different>() == 11);

  template <class T>
  // warn: redundant namespace qualification 'types::'
    requires(types::Outer::id() == 11)
  constexpr int visible()
      // warn: redundant namespace qualification 'types::'
    requires(types::Outer::id() == 11)
  {
    return 11;
  }
  static_assert(visible<foreign::Different>() == 11);

  void valueDoesNotHideType(int Outer)
  {
    // warn: redundant namespace qualification 'types::'
    using Selected = types::Outer::Inner;
    static_assert(std::is_class_v<Selected>);
  }
} // namespace types::constraints

namespace scope
{
  constexpr int value = 1;
  // warn: redundant namespace qualification 'scope::'
  constexpr int argument(int selected = scope::value)
  {
    return selected;
  }
  struct Aggregate
  {
    // warn: redundant namespace qualification 'scope::'
    int selected = scope::value;
  };
} // namespace scope

// Reusing the default expressions elsewhere must not change lookup or duplicate diagnostics.
static_assert(scope::argument() == 1 && scope::Aggregate{}.selected == 1);
namespace client
{
  constexpr int value = 2;
  static_assert(scope::argument() != value && scope::Aggregate{}.selected != value);
} // namespace client

namespace scope::parameters
{
  void ownDefault(int value = scope::value);
  void earlierDefault(int value, int selected = scope::value);
  void laterType(char value, decltype(scope::value)* selected);
  // warn: redundant namespace qualification 'scope::'
  void earlierType(decltype(scope::value)* selected, char value);
  // warn: redundant namespace qualification 'scope::'
  void ownDeclarator(int (&value)[sizeof(scope::value)]);
  void nested(void (*callback)(char value, decltype(scope::value)* selected));
  // warn: redundant namespace qualification 'scope::'
  void ended(void (*callback)(char value), decltype(scope::value)* selected);
  void renamed(char value, int selected);
  // warn: redundant namespace qualification 'scope::'
  void renamed(char other, int selected = scope::value);

  // warn: redundant namespace qualification 'scope::'
  decltype(scope::value)* leading(char value);
  auto trailing(char value) -> decltype(scope::value)*;
  static_assert(std::is_same_v<decltype(leading), decltype(trailing)>);
  void guarded(char value) noexcept(sizeof(scope::value) == sizeof(int));
  static_assert(noexcept(guarded('a')));

  static_assert(requires(char value) { requires std::is_same_v<decltype(scope::value), int const>; });
  static_assert(requires(char other) {
    // warn: redundant namespace qualification 'scope::'
    requires std::is_same_v<decltype(scope::value), int const>;
  });
} // namespace scope::parameters

namespace scope::blocks
{
  constexpr int sibling()
  {
    {
      enum
      {
        value = 2
      };
      static_assert(scope::value != value);
    }
    // warn: redundant namespace qualification 'scope::'
    return scope::value;
  }
  static_assert(sibling() == 1);

  struct ClassScope
  {
    constexpr int read() const { return scope::value; }
    enum
    {
      value = 2
    };
  };
  static_assert(ClassScope{}.read() == 1);

  struct Host
  {
    friend constexpr int inside(Host) { return scope::value; }
    friend constexpr int outside(Host);
    static constexpr int value = 2;
  };
  constexpr int outside(Host)
  {
    // warn: redundant namespace qualification 'scope::'
    return scope::value;
  }
  static_assert(inside(Host{}) == 1 && outside(Host{}) == 1);

  enum class Choice
  {
    value = 2
  };
  constexpr int imported()
  {
    using enum Choice;
    return scope::value;
  }
  static_assert(imported() == 1);

  constexpr int captures()
  {
    auto hidden = [value = 2] { return scope::value + value; };
    auto visible = [other = 2]
    {
      // warn: redundant namespace qualification 'scope::'
      return scope::value + other;
    };
    return hidden() + visible();
  }
  static_assert(captures() == 6);
} // namespace scope::blocks

namespace scope::owners
{
  template <int value> constexpr int selected = [] { return scope::value; }();
  template <int value>
  concept Enabled = [] { return scope::value == 1; }();
  template <int value, int N = [] { return scope::value; }()> constexpr int read()
  {
    return N;
  }
  template <int value> void guarded() noexcept([] { return scope::value == 1; }());
  static_assert(selected<7> == 1 && Enabled<7> && read<7>() == 1 && noexcept(guarded<7>()));

  constexpr int hidden(char value, int n = [] { return scope::value; }())
  {
    return n;
  }
  // warn: redundant namespace qualification 'scope::'
  constexpr int visible(char other, int n = [] { return scope::value; }())
  {
    return n;
  }
  static_assert(hidden(7) == 1 && visible(7) == 1);
} // namespace scope::owners

namespace associated
{
  struct Arg
  {
    int field;
  };
  struct Convertible
  {
    constexpr operator int() const { return 0; }
  };
  struct Hidden
  {
    friend constexpr int pick(Hidden, int) { return 22; }
  };
  constexpr int pick(Arg, int)
  {
    return 22;
  }
  constexpr int pick(Convertible, int)
  {
    return 22;
  }
  constexpr int pointer(Arg const*, int)
  {
    return 22;
  }
  constexpr int callback(void (*)(Arg), int)
  {
    return 22;
  }
  constexpr int member(int Arg::*, int)
  {
    return 22;
  }
  constexpr int overload(void (*)(int), int)
  {
    return 22;
  }
  void accept(Arg);
  void overloaded(int);
  void overloaded(Arg);
  constexpr Arg args[1]{};
} // namespace associated

namespace calls
{
  constexpr int pick(associated::Arg, long)
  {
    return 11;
  }
  constexpr int pick(associated::Hidden, long)
  {
    return 11;
  }
  constexpr int pick(int, int)
  {
    return 11;
  }
  constexpr int pointer(associated::Arg const*, long)
  {
    return 11;
  }
  constexpr int callback(void (*)(associated::Arg), long)
  {
    return 11;
  }
  constexpr int member(int associated::Arg::*, long)
  {
    return 11;
  }
  constexpr int overload(void (*)(int), long)
  {
    return 11;
  }
  constexpr int defaulted(int = 1, associated::Arg = {})
  {
    return 11;
  }
  namespace detail
  {
    constexpr int pick(associated::Arg, long)
    {
      return 11;
    }
  } // namespace detail
} // namespace calls

namespace calls::client
{
  // Full removal enables ADL; parentheses or a remaining qualifier keep it disabled.
  static_assert(calls::pick(associated::Arg{}, 1) == 11 && pick(associated::Arg{}, 1) == 22);
  static_assert(calls::pick(associated::Hidden{}, 1) == 11 && pick(associated::Hidden{}, 1) == 22);
  // warn: redundant namespace qualification 'calls::'
  static_assert((calls::pick)(associated::Arg{}, 1) == 11);
  // warn: redundant namespace qualification 'calls::'
  static_assert((&calls::pointer)(associated::args, 1) == 11);
  // warn: redundant namespace qualification 'calls::'
  static_assert(calls::detail::pick(associated::Arg{}, 1) == 11);

  // Use the argument as written, before implicit conversion, decay or overload resolution.
  static_assert(calls::pick(associated::Convertible{}, 1) == 11);
  // warn: redundant namespace qualification 'calls::'
  static_assert(calls::pick(static_cast<int>(associated::Convertible{}), 1) == 11);
  static_assert(calls::pointer(associated::args, 1) == 11);
  static_assert(calls::pointer(static_cast<associated::Arg const*>(nullptr), 1) == 11);
  // warn: redundant namespace qualification 'calls::'
  static_assert(calls::pointer(nullptr, 1) == 11);
  static_assert(calls::callback(associated::accept, 1) == 11);
  static_assert(calls::callback(&associated::accept, 1) == 11);
  static_assert(calls::member(&associated::Arg::field, 1) == 11);
  static_assert(calls::overload(associated::overloaded, 1) == 11);

  // warn: redundant namespace qualification 'calls::'
  static_assert(calls::defaulted(1) == 11);
  static_assert(calls::defaulted(1, associated::Arg{}) == 11);

  template <class T> constexpr int dependent()
  {
    return calls::pick(T{}, 1);
  }
  static_assert(dependent<int>() == 11 && dependent<associated::Convertible>() == 11);
} // namespace calls::client
