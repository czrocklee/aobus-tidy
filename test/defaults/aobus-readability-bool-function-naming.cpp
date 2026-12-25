// SPDX-License-Identifier: MIT

#include <coroutine>

struct Awaiter
{
  bool await_ready() const noexcept;
  bool await_suspend(std::coroutine_handle<>) noexcept;
  bool await_resume();
};

struct Task
{
  struct promise_type
  {
    Task get_return_object();
    std::suspend_never initial_suspend() noexcept;
    std::suspend_never final_suspend() noexcept;
    void return_void();
    void unhandled_exception();
  };
};

struct DefaultedAwaiter
{
  bool await_ready(int = 0) const;
  bool await_suspend(std::coroutine_handle<>, int = 0);
  bool await_resume(int = 0);
  // warn: bool function 'await_suspend'
  bool await_suspend(std::coroutine_handle<>, int, int);
};

struct LateDefaults
{
  bool await_ready(int) const;
  bool await_suspend(std::coroutine_handle<>, int);
  bool await_resume(int);
};

bool LateDefaults::await_ready(int = 0) const { return false; }
bool LateDefaults::await_suspend(std::coroutine_handle<>, int = 0) { return false; }
bool LateDefaults::await_resume(int = 0) { return true; }

Task run()
{
  if (co_await DefaultedAwaiter{}) co_return;
  if (co_await LateDefaults{}) co_return;
}

// warn: bool function 'await_ready'
bool await_ready();
// warn: bool function 'await_suspend'
bool await_suspend(std::coroutine_handle<>);

bool isReady();
bool WasResumed();
bool HasItems();
bool canWrite();
bool shouldRetry();
bool supportsSeeking();
bool needsRefresh();
bool matchesPattern();
bool acceptsValue();
bool covers();
bool tryOpen();
bool contains(int);
bool StartsWithText();
bool endsWithText();

// warn: bool function 'Island'
bool Island();
// warn: bool function 'HASItems'
bool HASItems();
// warn: bool function 'coverslip'
bool coverslip();

bool empty();
// warn: bool function 'Empty' must use a configured predicate prefix
bool Empty();
bool compare_exchange_strong();
bool compare_exchange_weak();
// warn: bool function 'emptyCache'
bool emptyCache();
// warn: bool function 'ready' must use a configured predicate prefix
bool ready();

// A coroutine also finds these names if the parameters have defaults or form a pack.
struct Yielding
{
  struct promise_type
  {
    Yielding get_return_object();
    std::suspend_never initial_suspend() noexcept;
    std::suspend_never final_suspend() noexcept;
    bool return_value(bool value);
    bool unhandled_exception();
    std::suspend_never yield_value(bool = false);
  };
};
struct PackAwaiter
{
  template <class... Args> bool await_ready(Args&&...);
  template <class... Args> bool await_suspend(Args&&...);
  bool await_resume(...);
};
struct NoAwaiter
{
  // warn: bool function 'await_suspend'
  template <class... Args> bool await_suspend(Args*...);
  // warn: bool function 'return_value'
  bool return_value();
  // warn: bool function 'return_value'
  bool return_value(bool, bool);
};
Yielding suspendAndReturn()
{
  co_yield true;
  co_await PackAwaiter{};
  co_return true;
}
