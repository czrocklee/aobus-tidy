// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#pragma once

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
