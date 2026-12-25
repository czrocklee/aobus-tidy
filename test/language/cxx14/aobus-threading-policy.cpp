// SPDX-License-Identifier: MIT

#include <mutex>
#include <thread>

// warn: 'status' is volatile
volatile int status;
void lock(std::mutex& mutex)
{
  std::unique_lock<std::mutex> guard(mutex);
  std::thread worker;
}
