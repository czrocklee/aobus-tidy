// SPDX-License-Identifier: MIT

#include "headers/local.h"
#include "headers/project/item.h"
#include "headers/strict/value.h"

#include <optional>
#include <utility>
#include <vector>

namespace library
{
  template <class T> struct Handle
  {
    T* value;
  };
} // namespace library

template <class T> struct Handle
{
};

namespace other
{
  template <class T> struct Owner
  {
    T* value;
  };

  template <class T> struct shared_ptr
  {
  };
} // namespace other

template <class... T> struct Collection
{
};

template <class T> using HandleList = std::vector<library::Handle<T>>;

template <class T> struct not_shared_ptr
{
};

template <class T> struct Pending
{
  // warn: use forward declaration instead of including the header for struct 'Item'
  std::pair<T, library::Handle<Item>> knownPointee;
  std::pair<T, library::Handle<T>> unknownPointee;
};

struct Client
{
  // warn: use forward declaration instead of including the header for struct 'Item'
  library::Handle<Item> item;
  Handle<Item> unrelated;
  not_shared_ptr<Item> unrelatedName;
  // warn: use forward declaration instead of including the header for struct 'Item'
  HandleList<Item> list;
  // warn: use forward declaration instead of including the header for struct 'Item'
  Collection<int, std::optional<other::Owner<Item const>>> owners;
  // warn: use forward declaration instead of including the header for struct 'Item'
  std::pair<Stored, std::vector<library::Handle<Item>>> values;

  std::optional<Handle<Item>> wrongNamespace;
  std::vector<other::shared_ptr<Item>> nonstandard;
  std::vector<not_shared_ptr<Item>> misleadingName;
  std::optional<library::Handle<Stored>> alsoByValue;
  std::vector<library::Handle<SameProvider>> needsStoredHeader;
  library::Handle<Local> local;
  std::optional<library::Handle<Local>> localList;
  Local copy;
};
