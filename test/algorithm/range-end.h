// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

#include <concepts>
#include <optional>
#include <type_traits>

// A search calls the free end() if the member does not return a sentinel.
struct Prefix
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  struct Point
  {
    int const* position;
    Point() = delete;
    constexpr Point(int const* pointer)
      : position{pointer}
    {
    }
    constexpr operator int const*() const { return position; }
  };
  constexpr Point end() const { return data + 1; }
  friend constexpr int const* end(Prefix const& prefix) { return prefix.data + 3; }
};
constexpr Prefix prefix;

// The free end() can also take an object that the range converts to.
struct View
{
  int const* last;
};
constexpr int const* end(View view)
{
  return view.last;
}
struct Convertible
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  constexpr Prefix::Point end() const { return data + 1; }
  constexpr operator View() const { return {data + 3}; }
};
struct Sentinel
{
  int const* last;
  constexpr Sentinel(struct Wrapped const& range);
};
struct Wrapped
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  constexpr Prefix::Point end() const { return data + 1; }
};
constexpr Sentinel::Sentinel(Wrapped const& wrapped)
  : last{wrapped.data + 3}
{
}
constexpr int const* end(Sentinel sentinel)
{
  return sentinel.last;
}
constexpr Convertible convertible;
constexpr Wrapped wrapped;

// Only one of the functions called end() returns the end that the search uses.
struct Overlaid
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  constexpr int const* end() const { return data + 3; }
  template<int Size>
  constexpr int const* end() const
  {
    return data + Size;
  }
};
struct Dispatching
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  virtual constexpr int const* end() const { return data + 3; }
};
struct Shortened : Dispatching
{
  constexpr int const* end() const override { return data + 1; }
};
constexpr Overlaid overlaid;
constexpr Shortened shortened;
constexpr Dispatching const& dispatching = shortened;

// The search prefers a member that returns a sentinel to any free end().
struct Preferred
{
  int data[3]{1, 2, 3};
  constexpr int const* begin() const { return data; }
  constexpr int const* end() const { return data + 3; }
  friend constexpr int const* end(Preferred const& range) { return range.data + 1; }
};
struct Mutable
{
  int data[3]{1, 2, 3};
  constexpr int* begin() { return data; }
  constexpr int* end() { return data + 3; }
  constexpr int const* begin() const { return data; }
  constexpr int const* end() const { return data + 1; }
};
constexpr Preferred preferred;

// A sentinel comparison need only be convertible to bool. Reversing the operands here returns a bool by value.
struct Verdict
{
  bool result;
  constexpr operator bool() const { return result; }
};
struct Limit
{
  int const* last;
  static constexpr bool answers[] = {false, true};
  friend constexpr bool const& operator==(int const* i, Limit s) { return answers[i == s.last]; }
  friend constexpr Verdict operator!=(int const* i, Limit s) { return {i != s.last}; }
  friend constexpr bool operator==(Limit s, int const* i) { return i == s.last; }
  friend constexpr bool operator!=(Limit s, int const* i) { return i != s.last; }
};
struct WithLimit
{
  int data[2]{1, 2};
  constexpr int const* begin() const { return data; }
  constexpr Limit end() const { return {data + 2}; }
};
constexpr WithLimit limited;

// items->end() stops after the first element, not at the end of the array.
struct Element
{
  int value;
  constexpr Element const* end() const { return this + 1; }
  constexpr bool operator==(Element const&) const = default;
};
constexpr Element items[]{{1}, {2}};

// The search loop compares a named sentinel. Comparing the temporaries can call a different overload.
struct Boundary
{
  int const* last;
  constexpr bool operator==(int const* p) const& { return p == last; }
  constexpr bool operator==(int const*) && { return true; }
  friend constexpr bool operator!=(int const*&&, Boundary&&) { return false; }
};
template<class End>
struct Bounded
{
  int data[2]{1, 2};
  constexpr int const* begin() const { return data; }
  constexpr End end() const { return {data + 2}; }
};
template<class End>
struct InheritedEnd : Bounded<End> {};
constexpr InheritedEnd<Boundary> bounded;

using Position = int const*;
// ranges::end drops the top-level const. Moving its result into an iterator must still yield the real end.
struct ConvertingEnd
{
  Position last;
  constexpr operator Position() const& { return last; }
  constexpr operator Position() && { return last; }
  constexpr operator Position() const&& { return nullptr; }
};
constexpr InheritedEnd<ConvertingEnd const> converting;

// The optional constructor forwards the sentinel's value category to StoredEnd.
struct WrappedEnd
{
  Position last;
};
struct StoredEnd
{
  Position last;
  constexpr StoredEnd(WrappedEnd const& s) : last{s.last} {}
  constexpr StoredEnd(WrappedEnd&&) : last{nullptr} {}
};
constexpr bool operator==(Position p, std::optional<StoredEnd> const& s) { return p == s->last; }
constexpr InheritedEnd<WrappedEnd> wrapping;

// Neither operand converts, but only a named sentinel binds to T&.
struct DirectEnd
{
  Position last;
  template<class T> requires std::same_as<std::remove_cv_t<T>, DirectEnd>
  friend constexpr bool operator==(Position p, T& s) { return p == s.last; }
  template<class T, class U> requires std::same_as<T, Position> && std::same_as<U, DirectEnd>
  friend constexpr bool operator==(T, U) { return false; }
};
constexpr InheritedEnd<DirectEnd> direct;

struct PlainEnd
{
  Position last;
  friend constexpr bool operator==(Position p, PlainEnd s) { return p == s.last; }
};
constexpr InheritedEnd<PlainEnd> plain;

// The trivial copy into operator== hides which reference the conversion supplied.
template<class End>
struct IndirectEnd
{
  End exact, other{nullptr};
  constexpr operator End const&() const& { return exact; }
  constexpr operator End const&() && { return other; }
};
constexpr InheritedEnd<IndirectEnd<PlainEnd>> indirect;

// ranges::end copies the base subobject. The member end() preserves the override.
struct VirtualEnd
{
  Position last{};
  virtual constexpr Position position() const { return last; }
  friend constexpr bool operator==(Position p, VirtualEnd const& s) { return p == s.position(); }
};
struct ShortEnd : VirtualEnd
{
  constexpr ShortEnd(Position p) { last = p; }
  constexpr Position position() const override { return last - 1; }
};
struct SliceBase
{
  int data[2]{1, 2};
  ShortEnd stop{data + 2};
  constexpr Position begin() const { return data; }
  constexpr VirtualEnd const& end() const { return stop; }
};
struct Sliced : SliceBase {};
constexpr Sliced sliced;
