// SPDX-License-Identifier: MIT

#include <mutex>
#include <thread>

// warn: is volatile; use std::atomic<>
volatile int shared;
int local;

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
