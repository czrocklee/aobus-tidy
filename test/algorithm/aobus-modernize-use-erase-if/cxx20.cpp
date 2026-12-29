// SPDX-License-Identifier: MIT

// In the MSVC STL, vector::iterator derives from const_iterator.
namespace std
{
  template<class T> struct vector
  {
    struct const_iterator {};
    struct iterator : const_iterator {};
    iterator begin();
    iterator end();
    iterator erase(const_iterator, const_iterator);
  };

  template<class Iterator, class T>
  Iterator remove(Iterator, Iterator, T const&);
} // namespace std

void erase(std::vector<int>& values, std::vector<int>& other)
{
  // warn: use std::erase instead of erase-remove idiom
  values.erase(std::remove(values.begin(), values.end(), 1), values.end());
  values.erase(std::remove(values.begin(), values.end(), 1), other.end());
  values.erase(std::remove<std::vector<int>::iterator, int>(values.begin(), values.end(), 1.5), values.end());
}
