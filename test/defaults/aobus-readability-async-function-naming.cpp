// SPDX-License-Identifier: MIT

#include <future>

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

struct Job
{
};
Job run();
