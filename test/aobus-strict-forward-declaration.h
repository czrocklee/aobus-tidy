// SPDX-License-Identifier: MIT

#include "headers/entry.h"
#include "headers/local.h"
#include "headers/project/item.h"
#include "headers/strict/accessor.h"
#include "headers/strict/aligned.h"
#include "headers/strict/checked.h"
#include "headers/strict/constant.h"
#include "headers/strict/derived.h"
#include "headers/strict/element.h"
#include "headers/strict/managed.h"
#include "headers/strict/metadata.h"
#include "headers/strict/nested.h"
#include "headers/strict/policy.h"
#include "headers/strict/position.h"
#include "headers/strict/product.h"
#include "headers/strict/query.h"
#include "headers/strict/sized.h"
#include "headers/strict/statics.h"
#include "headers/strict/step.h"
#include "headers/strict/value.h"

#include <cstddef>
#include <memory>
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
  // warn at knownPointee: use forward declaration instead of including the header for struct 'Item'
  std::pair<T, library::Handle<Item>> knownPointee;
  std::pair<T, library::Handle<T>> unknownPointee;
};

void submit(library::Handle<Item> item);
void submit(std::unique_ptr<int, ScalarDeleter> item);
void inspect(PolicyPeer* ptr);
inline int read(Accessor* ptr) { return ptr->get(); }
// warn at ptr: use forward declaration instead of including the header for struct 'Constant'
void inspect(Constant* ptr);
void inspect(Product* ptr);
inline std::shared_ptr<Product> create() { return std::make_shared<Product>(); }
inline std::shared_ptr<Entry> adopt(Entry* ptr)
{
  std::shared_ptr<Entry> result;
  result.reset(ptr);
  return result;
}

inline auto offset(Metadata*) { return offsetof(Metadata, value); }
inline std::shared_ptr<Element> adopt(Element* ptr) { return std::shared_ptr<Element>{ptr}; }
void inspect(Managed* ptr);
inline void clear(std::unique_ptr<Managed> ptr) { ptr.reset(); }

inline auto objectSize(Sized const& value) { return sizeof(value); }
void inspect(SizePeer* peer);
inline auto alignment(Aligned*) { return alignof(Aligned); }
inline void advance(Step* ptr) { ++ptr; }
inline Position* next(Position* ptr) { return 1 + ptr; }
void inspect(Outer::Nested* nested);
void inspect(Outer* outer);

inline Base* upcast(Derived* ptr) { return ptr; }
inline Base& upcast(Checked& value) { return value; }
inline int limit(Statics*) { return Statics::kLimit; }
inline int lookup(Query*) { return query(1); }

// Only the pointer or wrapper needs a complete type.
// warn: use forward declaration instead of including the header for struct 'Item'
inline auto pointerSize(Item* ptr) { return sizeof(ptr) + alignof(Item*) + sizeof(library::Handle<Item>); }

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
  Local* current;
  Local copies[2];
};
