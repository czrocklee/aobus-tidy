// SPDX-License-Identifier: MIT

#include <memory>

// warn: managed pointer variable 'item' should end with 'Ptr'
std::shared_ptr<int> item;
std::unique_ptr<int> nextPtr;
int* data;

using Handle = int const*;
using Owner = std::shared_ptr<int>;
Owner makeOwner();

struct State
{
  // warn: managed pointer variable '_observer' should end with 'Ptr'
  std::weak_ptr<int> _observer;
  // warn: pointer variable '_pRow' must not use Hungarian notation ('_p' prefix)
  Handle _pRow;
  Handle _preset;
  // warn: raw pointer variable 'callbackPtr' must not use the 'Ptr' suffix
  void (*callbackPtr)();
  void (*callback)();
};

// warn: raw pointer variable 'rowPtr' must not use the 'Ptr' suffix
void replace(Handle& rowPtr);
void replace(Handle& p, Owner);
// warn: pointer variable 'pOwnerPtr' must not use Hungarian notation ('p' prefix)
void save(Owner const& pOwnerPtr);

void instantiate()
{
  // warn: managed pointer variable 'copy' should end with 'Ptr'
  auto copy = std::make_shared<int>(1);
  // warn: raw pointer variable 'borrowedPtr' must not use the 'Ptr' suffix
  auto borrowedPtr = copy.get();
  auto borrowed = copy.get();
  // warn: managed pointer variable 'source' should end with 'Ptr'
  auto read = [](Owner const& source) { return *source; };
  auto readGeneric = [](auto const& source) { return *source; };
  read(copy);
  readGeneric(copy);
  readGeneric(copy.get());
}
