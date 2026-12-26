// SPDX-License-Identifier: MIT

#include <expected>
#include <optional>
#include <tuple>
#include <type_traits>

enum Status { Empty, Ready };
template <> struct std::tuple_size<Status> : std::integral_constant<std::size_t, 1> {};
template <> struct std::tuple_element<0, Status> { using type = int; };
template <std::size_t I> int get(Status status) { return static_cast<int>(status); }

namespace reversed
{
  enum Flags { Off, On };
  template <class T> struct Mask { Mask(int); };
  template <class T> bool operator==(Mask<std::type_identity_t<T>> const&, T);
} // namespace reversed

template <class T> concept CanCompareWithZero = requires(T value) { value != 0; };
static_assert(!CanCompareWithZero<reversed::Flags>);
static_assert(CanCompareWithZero<Status>);

void check(Status status, std::optional<int> opt, std::expected<int, int> res, reversed::Flags input)
{
  // Rewriting != can reverse the arguments of ==.
  if (auto flags = input) {}
  if (auto flags = input; flags) {}
  // The conversion tests the unnamed enum, not the binding returned by get().
  if (auto [code] = status) {}
  // warn: append '; code != 0'
  if (auto code = status) {}
  if (auto value = opt) {}
  if (auto value = res) {}
}
