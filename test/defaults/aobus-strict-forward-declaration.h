// SPDX-License-Identifier: MIT

#include "../headers/entry.h"
#include "../headers/local.h"
#include "../headers/project/item.h"
#include "../headers/strict/managed.h"
#include "../headers/strict/policy.h"
#include "../headers/strict/value.h"

#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

struct Entry;

// warn: use forward declaration instead of including the header for struct 'Item'
void inspect(Item const& item);
void inspect(Entry const& entry);
void inspect(Stored const& stored);

template <class T> struct Handle
{
};

struct Client
{
  // warn: use forward declaration instead of including the header for struct 'Item'
  Item* item;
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

  std::vector<std::shared_ptr<Stored>> alsoByValue;
  std::optional<std::shared_ptr<SameProvider>> needsStoredHeader;
  std::vector<std::unique_ptr<int, ScalarDeleter>> scalar;
  std::optional<std::shared_ptr<PolicyPeer>> needsDeleterHeader;
  std::optional<std::shared_ptr<Local>> alsoStored;
  std::pair<Handle<Local>, std::vector<Local>> copies;
};
