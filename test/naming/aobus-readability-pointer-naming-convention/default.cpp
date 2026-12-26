// SPDX-License-Identifier: MIT

#include <coroutine>
#include <memory>
#include <utility>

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

// The bare suffix and the placeholder are complete names.
struct Cursor
{
  std::unique_ptr<int> ptr;
  std::unique_ptr<int> _ptr;
  std::unique_ptr<int> ownerPtr_;
  // warn: managed pointer variable 'owner_' should end with 'Ptr'
  std::unique_ptr<int> owner_;
  int* raw;
};
void unused(std::unique_ptr<int> _, int* ptr);
void placeholder()
{
  auto _ = std::make_unique<int>();
}

struct Resource
{
  std::unique_ptr<int> valuePtr;
  int* data;
};
void bindings(std::pair<std::unique_ptr<int>, int*>& entry, Resource& resource)
{
  // warn: managed pointer variable 'first' should end with 'Ptr'
  auto& [first, second] = entry;
  // warn: managed pointer variable 'value' should end with 'Ptr'
  auto& [value, data] = resource;
  // warn: raw pointer variable 'dataPtr' must not use the 'Ptr' suffix
  auto& [valuePtr, dataPtr] = resource;
}

template <class T> struct Factory
{
  std::unique_ptr<T> load(T const&);
  template <class U> std::shared_ptr<U> share(U const&);
  T* find(T const&);

  void run(T const& value)
  {
    // warn: managed pointer variable 'owned' should end with 'Ptr'
    auto owned = std::make_unique<T>(value);
    // warn: managed pointer variable 'shared' should end with 'Ptr'
    auto const shared = std::make_shared<T>(value);
    auto sharedPtr = std::make_shared<T>(value);
    // warn: managed pointer variable 'loaded' should end with 'Ptr'
    auto loaded = this->load(value);
    // warn: managed pointer variable 'copied' should end with 'Ptr'
    auto copied = share(value);
    auto found = this->find(value);
    auto unknown = T::make(value);
  }
};

// The coroutine keeps an implicit copy of each parameter.
struct Coroutine
{
  struct promise_type
  {
    Coroutine get_return_object();
    std::suspend_never initial_suspend();
    std::suspend_never final_suspend() noexcept;
    void return_void();
    void unhandled_exception();
  };
};
Coroutine ignored(std::shared_ptr<int> key) // NOLINT(aobus-readability-pointer-naming-convention)
{
  co_return;
}
