// SPDX-License-Identifier: MIT

#include "input/entry.h"
#include "input/local.h"
// warn at #: replace this include with forward declaration: struct Item;$
#include "input/project/item.h"
// warn at #: replace this include with forward declaration: struct Accessor;$
#include "header/accessor.h"
#include "header/aligned.h"
#include "header/checked.h"
#include "header/constant.h"
#include "header/derived.h"
#include "header/element.h"
// warn at #: replace this include with forward declaration: struct Managed;$
#include "header/managed.h"
#include "header/metadata.h"
#include "header/nested.h"
#include "header/policy.h"
#include "header/position.h"
// warn at #: replace this include with forward declaration: struct Query;$
#include "header/query.h"
#include "header/sized.h"
#include "header/statics.h"
#include "header/step.h"
#include "header/value.h"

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
void inspect(Accessor* ptr);
void inspect(Item const& item);

struct Observer
{
  std::weak_ptr<Managed> observer;
  Managed* observed;
};

void query(Metadata* ptr, Metadata::Kind* kind);
// This overload is local. The provider's own calls, casts and static accesses do not retain it.
int query(char const*);
inline int lookup(Query*) { return query("local"); }
inline void* erased(Query* ptr) { return static_cast<void*>(ptr); }

void inspect(Entry const& entry);
void inspect(Stored const& stored);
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

inline Item& front(Item* ptr) { return *ptr; }
inline bool empty(Item* ptr) { return ptr == nullptr; }

template <class T> struct Handle
{
};

struct Client
{
  Item* item;
  std::weak_ptr<Outer::Nested> nested;
  Outer* enclosing;
  Handle<Local> value;
  std::vector<Handle<Item>> notConfigured;

  std::vector<std::unique_ptr<Item>> items;
  std::optional<std::shared_ptr<Item>> maybe;
  std::map<int, std::vector<std::unique_ptr<Managed>>> byId;
  std::variant<Stored, std::shared_ptr<Stored>, std::optional<std::shared_ptr<Managed const>>> choice;

  std::vector<std::shared_ptr<Stored>> alsoByValue;
  std::optional<std::shared_ptr<SameProvider>> needsStoredHeader;
  std::vector<std::unique_ptr<int, ScalarDeleter>> scalar;
  std::optional<std::shared_ptr<PolicyPeer>> needsDeleterHeader;
  std::optional<std::shared_ptr<Local>> alsoStored;
  std::pair<Handle<Local>, std::vector<Local>> copies;
};
