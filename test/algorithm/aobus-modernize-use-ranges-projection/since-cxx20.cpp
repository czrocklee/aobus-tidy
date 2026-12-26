// SPDX-License-Identifier: MIT

// The library has no std::ranges before C++20, but a project can provide one.
namespace std
{
  namespace ranges
  {
    struct Find
    {
      // Only the direct predicate form is available.
      template <class T, class Predicate>
      T* operator()(T (&range)[2], Predicate predicate) const
      {
        return predicate(range[0]) ? range : range + 2;
      }
      template <class T>
      T* operator()(T (&range)[2], bool T::* predicate) const
      {
        return range[0].*predicate ? range : range + 2;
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
  // warn: use a member pointer as the predicate instead of a lambda
  return std::ranges::find_if(items, [](Item const& item) { return item.valid; });
}
