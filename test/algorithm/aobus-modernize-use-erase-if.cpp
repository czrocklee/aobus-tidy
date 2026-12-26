// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors

#include <algorithm>
#include <iterator>
#include <list>
#include <vector>

using Values = std::vector<int>;
bool negative(int);
namespace other
{
  Values::iterator remove_if(Values::iterator, Values::iterator, bool (*)(int));
} // namespace other

#define PURGE(v) v.erase(std::remove_if(v.begin(), v.end(), negative), v.end())
#define REMOVE_ARGS v.begin(), v.end(), 6

void test(Values& v, Values& w, std::list<int>& nodes)
{
  // warn: use std::erase_if instead of erase-remove_if idiom
  v.erase(std::remove_if(v.begin(), v.end(), negative), v.end());
  // warn: use std::erase instead of erase-remove idiom
  v.erase(std::remove(v.begin(), v.end(), 5), v.end());
  // warn: use std::erase instead of erase-remove idiom
  v.erase(std::remove(REMOVE_ARGS), v.end());

  v.erase(std::remove_if(v.begin() + 1, v.end() - 1, negative), v.end());
  auto it = std::remove_if(v.begin(), v.end(), negative);
  v.erase(other::remove_if(v.begin(), v.end(), negative), v.end());
  PURGE(v);
  auto after = v.erase(std::remove(v.begin(), v.end(), 5), v.end());
  auto result = ({ v.erase(std::remove(v.begin(), v.end(), 5), v.end()); });
  (void)(result == v.end());
  v.erase(std::remove(v.begin(), v.end(), 5), w.end());
  v.erase(std::remove(v.begin(), w.end(), 5), v.end());
  v.erase(std::remove(v.begin(), v.end(), 5), v.end() - 1);
  nodes.erase(std::remove(nodes.begin(), nodes.end(), 5), nodes.end());
}

void unbraced(Values& v, bool on, std::vector<Values>& rows)
{
  if (on)
    // warn: use std::erase instead of erase-remove idiom
    v.erase(std::remove(v.begin(), v.end(), 1), v.end());
  else
    // warn: use std::erase_if instead of erase-remove_if idiom
    v.erase(std::remove_if(v.begin(), v.end(), negative), v.end());
  for (auto& row : rows)
    // warn: use std::erase instead of erase-remove idiom
    row.erase(std::remove(row.begin(), row.end(), 2), row.end());
  while (on)
    // warn: use std::erase instead of erase-remove idiom
    v.erase(std::remove(v.begin(), v.end(), 3), v.end());
  do
    // warn: use std::erase instead of erase-remove idiom
    v.erase(std::remove(v.begin(), v.end(), 4), v.end());
  while (on);
  for (int i = 0; i < 2; ++i)
    // warn: use std::erase instead of erase-remove idiom
    v.erase(std::remove(v.begin(), v.end(), i), v.end());
  if (v.erase(std::remove(v.begin(), v.end(), 4), v.end()) == v.end())
    return;
  if (auto after = v.erase(std::remove(v.begin(), v.end(), 5), v.end()); after != v.end())
    return;
}

Values::iterator dispatch(Values& v, int key)
{
  switch (key)
  {
  case 0:
    // warn: use std::erase instead of erase-remove idiom
    v.erase(std::remove(v.begin(), v.end(), 1), v.end());
    break;
  case 1:
    return v.erase(std::remove(v.begin(), v.end(), 2), v.end());
  default:
    // warn: use std::erase_if instead of erase-remove_if idiom
    v.erase(std::remove_if(v.begin(), v.end(), negative), v.end());
  }
  return v.end();
}

struct Store
{
  Values items;
};

struct Proxy
{
  Store* operator->();
};

template <class T> void purge(std::vector<T>& v)
{
  // warn: use std::erase instead of erase-remove idiom
  v.erase(std::remove(v.begin(), v.end(), 0), v.end());
}

Values::iterator paths(Store& a, Store& b, Proxy proxy)
{
  // warn: use std::erase instead of erase-remove idiom
  a.items.erase(std::remove(a.items.begin(), a.items.end(), 1), a.items.end());
  a.items.erase(std::remove(a.items.begin(), a.items.end(), 1), b.items.end());
  a.items.erase(std::remove(b.items.begin(), b.items.end(), 1), b.items.end());
  proxy->items.erase(std::remove(proxy->items.begin(), proxy->items.end(), 1), proxy->items.end());
  auto& [items] = a;
  // warn: use std::erase_if instead of erase-remove_if idiom
  items.erase(std::remove_if(items.begin(), items.end(), negative), items.end());
  purge(items);
  return items.erase(std::remove(items.begin(), items.end(), 1), items.end());
}

#define RUN(statement) do { statement; } while (false)
#define ERASE(v, first) v.erase(first, v.end())

void spellings(Values& v, Values& w, Store& a, Store& b)
{
  // warn: use std::erase instead of erase-remove idiom
  (void)v.erase(std::remove(v.begin(), v.end(), 1), v.end());
  // warn: use std::erase instead of erase-remove idiom
  static_cast<void>(v.erase(std::remove(v.begin(), v.end(), 1), v.end()));
  // warn: use std::erase instead of erase-remove idiom
  v.erase(std::remove(v.begin(), v.end(), 1), v.cend());
  // warn: use std::erase instead of erase-remove idiom
  a.items.erase(std::remove(std::begin(a.items), std::end(a.items), 1), std::end(a.items));
#if __cplusplus >= 202002L
  // warn: use std::erase_if instead of erase-remove_if idiom
  v.erase(std::remove_if(std::ranges::begin(v), std::ranges::end(v), negative), std::cend(v));
#endif
  // warn: use std::erase_if instead of erase-remove_if idiom
  RUN(v.erase(std::remove_if(v.begin(), v.end(), negative), v.end()));

  ERASE(v, std::remove(v.begin(), v.end(), 1));
  v.erase(std::remove(v.begin(), v.end(), 1), w.cend());
  a.items.erase(std::remove(std::begin(a.items), std::end(a.items), 1), std::end(b.items));
  (void)(v.erase(std::remove(v.begin(), v.end(), 1), v.end()) == v.end());
}

#if __cplusplus >= 202002L
// Explicit template arguments convert the value.
constexpr bool converted()
{
  Values v{1, 2};
  v.erase(std::remove<Values::iterator, int>(v.begin(), v.end(), 1.5), v.end());
  return v.size() == 1;
}
static_assert(converted());
#endif

void receivers(Values* pointer, Values* other, Store& holder, int state)
{
  // warn: use std::erase instead of erase-remove idiom
  pointer->erase(std::remove(pointer->begin(), pointer->end(), 1), pointer->end());
  pointer->erase(std::remove(other->begin(), other->end(), 1), pointer->end());
  if (state > 0)
  {
    goto last;
  }
  // warn: use std::erase instead of erase-remove idiom
  [[likely]] holder.items.erase(std::remove(holder.items.begin(), holder.items.end(), 1), holder.items.end());
last:
  // warn: use std::erase_if instead of erase-remove_if idiom
  pointer->erase(std::remove_if(pointer->begin(), pointer->end(), negative), pointer->end());
}

// std::erase does not accept the other container.
struct Sequence
{
  int* begin();
  int* end();
  int* erase(int* first, int* last);
};
template<class Container>
void eraseFrom(Container& container)
{
  container.erase(std::remove(container.begin(), container.end(), 1), container.end());
}
template<class Container>
void eraseFromVector(Container& container)
{
  // warn: use std::erase instead of erase-remove idiom
  container.erase(std::remove(container.begin(), container.end(), 1), container.end());
}
template<class... Containers>
void eraseFromEach(Containers&... items)
{
  (static_cast<void>(items.erase(std::remove(items.begin(), items.end(), 1), items.end())), ...);
}
template<class... Containers>
void eraseFromVectors(Containers&... items)
{
  // warn: use std::erase instead of erase-remove idiom
  (static_cast<void>(items.erase(std::remove(items.begin(), items.end(), 1), items.end())), ...);
}
void eraseFromBoth(Values& values, std::vector<long>& others, Sequence& sequence)
{
  eraseFrom(values);
  eraseFrom(sequence);
  eraseFromVector(values);
  eraseFromVector(others);
  eraseFromEach(sequence, values);
  eraseFromVectors(values, others);
}
