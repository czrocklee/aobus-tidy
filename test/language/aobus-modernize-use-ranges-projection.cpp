// SPDX-License-Identifier: MIT

// The library has no std::ranges before C++20, but a project can provide one.
namespace std
{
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

struct Item
{
  bool valid;
};
Item* find(Item (&items)[2])
{
  // warn: use a projection instead of a single-argument lambda
  return std::ranges::find_if(items, [](Item const& item) { return item.valid; });
}
