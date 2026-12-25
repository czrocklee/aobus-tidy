// SPDX-License-Identifier: MIT

#include <array>
#include <chrono>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

struct Worker
{
  // warn at worker: prefer std::jthread over std::thread
  std::thread worker;
  volatile int device;
};

volatile int status;

void useLock(std::unique_lock<std::mutex>& guard);

void lock(std::mutex& mutex)
{
  // warn at guard: prefer std::scoped_lock
  std::unique_lock guard{mutex};
  std::unique_lock deferred{mutex, std::defer_lock};
}

void unlockEarly(std::mutex& mutex)
{
  std::unique_lock guard{mutex};
  guard.unlock();
}

template<class Lock>
void generic(std::mutex& mutex)
{
  Lock guard{mutex};
}
template void generic<std::unique_lock<std::mutex>>(std::mutex&);

void passLock(std::mutex& mutex)
{
  std::unique_lock guard{mutex};
  useLock(guard);
}

std::unique_lock<std::mutex> acquire(std::mutex& mutex)
{
  std::unique_lock guard{mutex};
  return guard;
}

void transfer(std::mutex& mutex)
{
  std::unique_lock first{mutex};
  std::unique_lock<std::mutex> second;
  first.swap(second);
}

void capture(std::mutex& mutex)
{
  std::unique_lock owned{mutex};
  auto hold = [guard = std::move(owned)] {};
}

void timeout(std::timed_mutex& mutex)
{
  std::unique_lock guard{mutex, std::chrono::seconds{1}};
  if (!guard.owns_lock())
    return;
}

void inspect(std::mutex& mutex)
{
  std::unique_lock guard{mutex};
  (void)guard.mutex();
}

void move(std::unique_lock<std::mutex> incoming)
{
  std::unique_lock guard{std::move(incoming)};
}

void simple(std::mutex& mutex)
{
  // warn: prefer std::scoped_lock
  auto guard = std::unique_lock<std::mutex>{mutex};
}

// The receiver fixes the type of the variable.
void adopt(
    // warn: prefer std::jthread over std::thread
    std::thread worker);
void watch(std::thread& worker);
std::thread spawn()
{
  std::thread worker{[] {}};
  return worker;
}
void handOver(Worker& owner, std::vector<std::thread>& workers)
{
  std::thread moved{[] {}};
  adopt(std::move(moved));
  std::thread stored{[] {}};
  workers.push_back(std::move(stored));
  std::thread watched{[] {}};
  watch(watched);
  std::thread assigned{[] {}};
  owner.worker = std::move(assigned);
  // warn: prefer std::jthread over std::thread
  std::thread joined{[] {}};
  joined = std::thread{[] {}};
  joined.join();
  auto run = [&]
  {
    std::thread captured{[] {}};
    adopt(std::move(captured));
    // warn: prefer std::jthread over std::thread
    std::thread local{[] {}};
    local.join();
  };
}
struct Owner
{
  // warn: prefer std::jthread over std::thread
  std::thread worker;
  explicit Owner(std::thread input)
    : worker{std::move(input)}
  {
  }
};

// An array or a container owns its threads.
struct Pool
{
  // warn: prefer std::jthread over std::thread for 'workers'
  std::thread workers[4];
  // warn: prefer std::jthread over std::thread for 'dynamic'
  std::vector<std::thread> dynamic;
  // warn: prefer std::jthread over std::thread for 'optional'
  std::optional<std::array<std::thread, 2>> optional;
  std::vector<std::jthread> modern;
  std::vector<std::thread>* borrowed;
  std::vector<std::thread::id> ids;
  std::vector<std::thread*> pointers;
};
void localPool()
{
  // warn: prefer std::jthread over std::thread for 'workers'
  std::vector<std::thread> workers;
  workers.emplace_back([] {});
  for (auto& worker : workers)
    worker.join();
}

// A function can also fix the type through an element of the container.
void watchAll(std::thread* first, std::size_t count);
void watchReference(std::reference_wrapper<std::thread> worker);
void watchIterator(std::vector<std::thread>::iterator position);
void observe(std::thread::id id, std::size_t count);
std::thread& handOverElements(std::map<int, int> const& names)
{
  std::vector<std::thread> workers;
  watch(workers.back());
  std::vector<std::thread> indexed;
  watch(indexed[0]);
  std::thread array[2];
  watch(array[1]);
  std::thread decayed[2];
  watchAll(decayed, 2);
  std::vector<std::thread> pointed;
  watchAll(pointed.data(), pointed.size());
  std::thread addressed;
  watchAll(&addressed, 1);
  std::vector<std::thread> iterated;
  for (auto& worker : iterated)
    watch(worker);
  std::map<int, std::thread> mapped;
  for (auto& [key, worker] : mapped)
    watch(worker);
  std::vector<std::thread> stepped;
  for (auto position = stepped.begin(); position != stepped.end(); ++position)
    watch(*position);
  std::vector<std::thread> positioned;
  watchIterator(positioned.begin());
  std::vector<std::thread> aliased;
  auto& front = aliased.front();
  watch(front);
  std::vector<std::thread> wrapped;
  watchReference(wrapped.front());
  std::optional<std::thread> optional;
  watch(*optional);
  static std::vector<std::thread> returned;
  return returned.front();
}
void keepElements()
{
  // warn: prefer std::jthread over std::thread for 'workers'
  std::vector<std::thread> workers;
  workers.reserve(workers.size() + 1);
  workers.emplace_back([&workers] { observe(workers.back().get_id(), workers.size()); });
  observe(workers.front().get_id(), workers.size());
  for (auto position = workers.begin(), last = position; position != workers.end(); ++position)
    position->join();
  // warn: prefer std::jthread over std::thread for 'worker'
  std::thread worker{[] {}};
  observe(worker.get_id(), 1);
}
