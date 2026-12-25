// SPDX-License-Identifier: MIT

// The library has no std::ranges before C++20, but a project can provide one.
namespace std
{
  template <class T> T* end(T (&range)[2])
  {
    return range + 2;
  }
  namespace ranges
  {
    struct Find
    {
      template <class T, class Predicate, class Projection = int>
      T* operator()(T (&range)[2], Predicate predicate, Projection = {}) const
      {
        return predicate(range[0]) ? range : range + 2;
      }
    };
    inline constexpr Find find_if{};
  } // namespace ranges
} // namespace std

bool isNegative(int value);
bool find(int (&values)[2])
{
  // warn: use std::ranges::any_of instead of std::ranges::find_if != end()
  return std::ranges::find_if(values, isNegative) != std::end(values);
}
