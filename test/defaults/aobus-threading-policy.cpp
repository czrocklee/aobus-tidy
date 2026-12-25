// SPDX-License-Identifier: MIT

#include <atomic>
#include <csignal>
#include <cstdint>
#include <mutex>
#include <thread>

// warn: is volatile; use std::atomic<>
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

template<class T>
void process()
{
  T value{};
  // warn: is volatile; use std::atomic<>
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
volatile std::atomic<int> atomics[2][2];
// warn: is volatile; use std::atomic<>
volatile bool flags[2];
// warn: is volatile; use std::atomic<>
volatile std::uint32_t registerCopy;
