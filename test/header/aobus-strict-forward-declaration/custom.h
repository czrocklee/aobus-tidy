// SPDX-License-Identifier: MIT

// option: CustomSmartPointerNames=Owner;::library::Handle

#include "input/entry.h"
#include "input/local.h"
// warn at #: replace this include with forward declaration: struct Item;$
#include "input/project/item.h"
#include "header/accessor.h"
#include "header/alias.h"
#include "header/aligned.h"
#include "header/checked.h"
// warn at #: replace this include with forward declaration: struct Constant;$
#include "header/constant.h"
#include "header/derived.h"
#include "header/element.h"
#include "header/managed.h"
#include "header/metadata.h"
#include "header/nested.h"
#include "header/policy.h"
#include "header/position.h"
#include "header/product.h"
#include "header/query.h"
#include "header/sized.h"
#include "header/statics.h"
#include "header/step.h"
#include "header/value.h"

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
  std::pair<T, library::Handle<Item>> knownPointee;
  std::pair<T, library::Handle<T>> unknownPointee;
};

void inspect(Constant* ptr);
void submit(library::Handle<Item> item);
void submit(std::unique_ptr<int, ScalarDeleter> item);
void inspect(PolicyPeer* ptr);
inline int read(Accessor* ptr) { return ptr->get(); }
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
inline auto pointerSize(Item* ptr) { return sizeof(ptr) + alignof(Item*) + sizeof(library::Handle<Item>); }

struct Client
{
  library::Handle<Item> item;
  Handle<Item> unrelated;
  not_shared_ptr<Item> unrelatedName;
  HandleList<Item> list;
  Collection<int, std::optional<other::Owner<Item const>>> owners;
  std::pair<Stored, std::vector<library::Handle<Item>>> values;

  ItemAlias* alias;
  std::unique_ptr<ItemAlias> owned;
  std::vector<std::shared_ptr<ItemAlias const>> aliases;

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
