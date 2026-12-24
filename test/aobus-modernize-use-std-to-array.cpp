// SPDX-License-Identifier: MIT

#include <array>
#include <type_traits>

// warn: use std::to_array instead of std::array
constexpr std::array<int, 2> values{1, 2};
#if __cplusplus >= 202002L
constexpr auto deduced = std::to_array({1, 2});
static_assert(std::is_same_v<decltype(std::to_array<const int>({1, 2})), std::array<int, 2>>);
#endif
std::array<int, 0> empty{{}};
std::array<int, 3> buffer{};
std::array<int, 3> partial{1, 2};
std::array<int, 4> nested{{1, 2}};
constexpr std::array simple{1, 2};
// warn: use std::to_array instead of std::array
std::array<int, 2> full{{1, 2}};
std::array<int, 2> copy = full;
std::array<const int, 2> immutable{1, 2};
std::array<volatile int, 2> observable{1, 2};
std::array<int[2], 2> matrix{{{1, 2}, {3, 4}}};
// warn: use std::to_array instead of std::array
std::array<const int*, 2> pointers{nullptr, nullptr};

struct Fixed
{
  Fixed(int);
  Fixed(Fixed const&) = delete;
};
struct Movable
{
  Movable(int);
  Movable(Movable&&);
};
static_assert(!std::is_move_constructible_v<Fixed>);
std::array<Fixed, 2> fixed{1, 2};
// warn: use std::to_array instead of std::array
std::array<Movable, 2> moved{1, 2};
// warn: use std::to_array instead of std::array
std::array repeated{Movable{1}, Movable{2}};
