// SPDX-License-Identifier: MIT

#include <array>
#include <future>
#include <iterator>
#include <type_traits>

// warn: 'download' must end with 'Async'
std::future<int> download();
std::shared_future<int> downloadAsync();
// warn: 'sharedDownload' must end with 'Async'
std::shared_future<int> sharedDownload();
std::shared_future<int> const& currentDownload();

template <class T> std::future<T> makeAsync(T);

template <class T>
// warn: 'startWork' must end with 'Async'
auto startWork(T value)
{
  return makeAsync(value);
}

template <class T>
// warn: 'startMany' must end with 'Async'
auto startMany(T value)
{
  T copy = value;
  return makeAsync(copy);
}

template <class T>
// warn: 'queue' must end with 'Async'
auto queue(T value)
{
  auto task = makeAsync(value);
  return task;
}

template <class T> auto passThrough(T value)
{
  auto copy = value;
  return copy;
}

void instantiate()
{
  startWork(1);
  startWork(2.0);
  startMany(1);
  queue(1);
  passThrough(downloadAsync());
}

template <class T> std::future<int> dispatchAsync(T);
namespace cache
{
  struct Key
  {
  };
  int dispatchAsync(Key);
  int makeAsync(Key, int);
} // namespace cache

template <class T> auto submit(T input)
{
  return dispatchAsync(input);
}
static_assert(std::is_same_v<decltype(submit(1)), std::future<int>>);
static_assert(std::is_same_v<decltype(submit(cache::Key{})), int>);

// warn: 'submitFixed' must end with 'Async'
template <class T> auto submitFixed(T input)
{
  return ::dispatchAsync(input);
}
static_assert(std::is_same_v<decltype(submitFixed(cache::Key{})), std::future<int>>);

// warn: 'empty' must end with 'Async'
std::future<int> empty(int);
template <class T> auto probe(T const& input)
{
  return empty(input);
}
static_assert(std::is_same_v<decltype(probe(1)), std::future<int>>);
static_assert(std::is_same_v<decltype(probe(std::array<int, 1>{})), bool>);

struct Job
{
};
Job run();
