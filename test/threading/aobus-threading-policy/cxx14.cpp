// SPDX-License-Identifier: MIT

#include <mutex>
#include <thread>

// warn: 'status' is volatile
volatile int status;

using Callback = void (*)(volatile int);
void install(void (*callback)(volatile int state));
// warn at value: 'value' is volatile
void send(volatile int value);
// warn at volatile: an unnamed parameter is volatile
void consume(volatile int);
#define PARAMETER volatile int
void receive(PARAMETER);

void lock(std::mutex& mutex)
{
  std::unique_lock<std::mutex> guard(mutex);
  std::thread worker;
}
