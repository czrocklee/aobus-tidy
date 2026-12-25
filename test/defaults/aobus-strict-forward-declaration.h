// SPDX-License-Identifier: MIT

#include "../headers/entry.h"
#include "../headers/local.h"
#include "../headers/project/item.h"
#include "../headers/strict/accessor.h"
#include "../headers/strict/alias.h"
#include "../headers/strict/aligned.h"
#include "../headers/strict/checked.h"
#include "../headers/strict/constant.h"
#include "../headers/strict/derived.h"
#include "../headers/strict/element.h"
#include "../headers/strict/managed.h"
#include "../headers/strict/metadata.h"
#include "../headers/strict/nested.h"
#include "../headers/strict/policy.h"
#include "../headers/strict/position.h"
#include "../headers/strict/query.h"
#include "../headers/strict/sized.h"
#include "../headers/strict/statics.h"
#include "../headers/strict/step.h"
#include "../headers/strict/value.h"

#include <map>
#include <memory>
#include <optional>
#include <typeinfo>
#include <utility>
#include <variant>
#include <vector>

struct Entry;

std::shared_ptr<Managed> acquire();
inline void release() { auto owner = acquire(); owner.reset(); }
void submit(std::unique_ptr<Query> query);
namespace other
{
  template <class T> std::shared_ptr<T> make_shared();
  struct Sink { template <class T> void reset(T*); };
}
inline void forward(other::Sink& sink)
{
  sink.reset(other::make_shared<Managed>().get());
}
// warn: use forward declaration instead of including the header for struct 'Accessor'
void inspect(Accessor* ptr);
// warn: use forward declaration instead of including the header for struct 'Item'
void inspect(Item const& item);
void inspect(Entry const& entry);
void inspect(Stored const& stored);

void query(Metadata* ptr, Metadata::Kind* kind);
inline auto const& info(Aligned* ptr) { return typeid(*ptr); }

inline int limit(Constant*) { return kLimit; }
inline auto objectSize(Sized*) { return sizeof(Sized); }
inline Element& at(Element* ptr, int index) { return ptr[index]; }
inline auto distance(Position* first, Position* last) { return last - first; }
inline void skip(Step* ptr, int count) { ptr += count; }

void inspect(Derived* ptr);
inline Derived* downcast(Base* ptr) { return static_cast<Derived*>(ptr); }
void inspect(Checked* ptr);
inline Checked* checked(Base* ptr) { return dynamic_cast<Checked*>(ptr); }
inline int inherited(Statics* ptr) { return ptr->kDefault; }

// This overload is local. The provider's own calls, casts and static accesses do not retain it.
int query(char const*);
// warn: use forward declaration instead of including the header for struct 'Query'
inline int lookup(Query*) { return query("local"); }
// warn: use forward declaration instead of including the header for struct 'Query'
inline void* erased(Query* ptr) { return static_cast<void*>(ptr); }

// warn: use forward declaration instead of including the header for struct 'Item'
inline Item& front(Item* ptr) { return *ptr; }
// warn: use forward declaration instead of including the header for struct 'Item'
inline bool empty(Item* ptr) { return ptr == nullptr; }

template <class T> struct Handle
{
};

struct Client
{
  // warn: use forward declaration instead of including the header for struct 'Item'
  Item* item;
  std::weak_ptr<Managed> observer;
  // warn: use forward declaration instead of including the header for struct 'Managed'
  Managed* observed;
  std::weak_ptr<Outer::Nested> nested;
  Outer* enclosing;
  Handle<Local> value;
  std::vector<Handle<Item>> notConfigured;

  // warn: use forward declaration instead of including the header for struct 'Item'
  std::vector<std::unique_ptr<Item>> items;
  // warn: use forward declaration instead of including the header for struct 'Item'
  std::optional<std::shared_ptr<Item>> maybe;
  // warn: use forward declaration instead of including the header for struct 'Managed'
  std::map<int, std::vector<std::unique_ptr<Managed>>> byId;
  // warn: use forward declaration instead of including the header for struct 'Managed'
  std::variant<Stored, std::shared_ptr<Stored>, std::optional<std::shared_ptr<Managed const>>> choice;

  ItemAlias* alias;
  std::unique_ptr<ItemAlias> owned;
  std::vector<std::shared_ptr<ItemAlias const>> aliases;
  std::vector<std::shared_ptr<Stored>> alsoByValue;
  std::optional<std::shared_ptr<SameProvider>> needsStoredHeader;
  std::vector<std::unique_ptr<int, ScalarDeleter>> scalar;
  std::optional<std::shared_ptr<PolicyPeer>> needsDeleterHeader;
  std::optional<std::shared_ptr<Local>> alsoStored;
  std::pair<Handle<Local>, std::vector<Local>> copies;
};
