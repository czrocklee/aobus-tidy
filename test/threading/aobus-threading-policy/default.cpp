// SPDX-License-Identifier: MIT

#include <atomic>
#include <csignal>
#include <cstdint>
#include <mutex>
#include <thread>
#include <type_traits>

// warn: 'shared' is volatile; for inter-thread synchronization use std::atomic or a lock
volatile int shared;
int local;

template<class T>
struct Storage
{
  T value;
  // warn: prefer std::jthread over std::thread
  std::thread worker;
};
Storage<std::thread> threads;
Storage<volatile int> instantiated;

template<class T>
void process()
{
  T value{};
  // warn: 'flag' is volatile
  volatile T flag{};
}
template void process<volatile int>();

template <class T> T object{};
// warn: prefer std::jthread over std::thread
template <> std::thread object<int>{};
// warn: prefer std::jthread over std::thread
template <class T> std::thread worker{};

void instantiate()
{
  (void)object<std::thread>;
  (void)object<volatile int>;
  (void)worker<int>;
}

#define DECLARE_STATUS volatile int macroStatus
DECLARE_STATUS;

void start(std::mutex& mutex)
{
  // warn: prefer std::jthread over std::thread
  std::thread worker;
  // warn: prefer std::scoped_lock
  std::unique_lock guard{mutex};
}

int main()
{
  std::thread worker;
}

// These types already state how they are shared.
volatile std::atomic<int> counter;
volatile std::sig_atomic_t interrupted;
volatile sig_atomic_t stopped;
using Flag = std::sig_atomic_t;
Flag volatile flagged;
volatile std::sig_atomic_t signals[2];
volatile std::type_identity_t<Flag> pending;
// warn at count: 'count' is volatile
volatile std::type_identity_t<int> count;
volatile std::atomic<int> atomics[2][2];
// warn: 'flags' is volatile
volatile bool flags[2];
// warn: 'registerCopy' is volatile
volatile std::uint32_t registerCopy;

struct Registers
{
  // warn at ready: 'ready' is volatile; for inter-thread synchronization use std::atomic or a lock
  volatile bool ready;
  using Word = volatile unsigned;
  // warn at words: 'words' is volatile
  Word words[2][3];
  unsigned : 3;
  // warn at enabled: 'enabled' is volatile
  volatile unsigned enabled : 1;
  volatile int* pointer;
  volatile int& reference = shared;
  // warn at address: 'address' is volatile
  int* volatile address;
  DECLARE_STATUS;

  using Counter = std::atomic<int>;
  volatile Counter counts[2];
  volatile std::atomic_flag busy;
  volatile std::atomic_ref<int> view;
  volatile Flag events[2];
  using Signals = std::type_identity_t<Flag[2]>;
  volatile Signals received;
};

template<class> using SignalFlag = std::sig_atomic_t;
template<class T>
struct State
{
  // warn at value: 'value' is volatile
  volatile T value;
  volatile std::atomic<T> atomicValue;
  using View = std::atomic_ref<T>;
  volatile View views[2];
  volatile SignalFlag<T> signal;
};
template struct State<int>;
