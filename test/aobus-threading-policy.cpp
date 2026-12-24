// SPDX-License-Identifier: MIT

#include <mutex>
#include <thread>

struct Worker
{
  // warn: prefer std::jthread over std::thread
  std::thread worker;
  volatile int device;
};

volatile int status;

void useLock(std::unique_lock<std::mutex>& guard);

void lock(std::mutex& mutex)
{
  // warn: prefer std::scoped_lock
  std::unique_lock guard{mutex};
  std::unique_lock deferred{mutex, std::defer_lock};
}

void unlockEarly(std::mutex& mutex)
{
  std::unique_lock guard{mutex};
  guard.unlock();
}

void passLock(std::mutex& mutex)
{
  std::unique_lock guard{mutex};
  useLock(guard);
}
