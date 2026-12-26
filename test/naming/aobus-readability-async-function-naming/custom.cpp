// SPDX-License-Identifier: MIT
// option: TaskTypes=::net::Promise;net::Job
// option: Suffix=Later

namespace net
{
  template <class T> struct Promise
  {
  };
  struct Job
  {
  };
} // namespace net
using Pending = net::Promise<int>;
// warn at launchAsync: Task-returning function 'launchAsync' must end with 'Later'
Pending launchAsync();
Pending launchLater();
Pending& current();
// warn at run: 'run' must end with 'Later'
net::Job run();

template <class T>
// warn: 'prepare' must end with 'Later'
net::Promise<T> prepare();

template <class T> struct Worker
{
  T start();
};
template <> Pending Worker<Pending>::start();
Worker<net::Job> generic;

template <class T> T identity(T value)
{
  return value;
}
auto pending = identity(launchLater());
template <class T> auto forwardValue(T value)
{
  return value;
}
auto forwarded = forwardValue(launchLater());
template <class T>
// warn: 'schedule' must end with 'Later'
auto schedule(T)
{
  return net::Promise<T>{};
}
auto scheduled = schedule(1);
auto another = schedule(2.0);

template <class T>
// warn: 'stage' must end with 'Later'
auto stage(T)
{
  net::Promise<T> result{};
  return result;
}

template <class T>
// warn: 'choose' must end with 'Later'
auto choose(bool cached, T)
{
  if (cached)
    return net::Promise<T>{};
  return net::Promise<T>{};
}

template <bool Async, class T>
// warn: 'dispatch' must end with 'Later'
auto dispatch(T value)
{
  if constexpr (!Async)
    return value;
  else
    return net::Promise<T>{};
}

template <bool Wrap, class T> auto maybeWrap(T value)
{
  if constexpr (Wrap)
    return net::Promise<T>{};
  else
    return value;
}

template <class T> auto relay(T value)
{
  auto launch = [] { return Pending{}; };
  struct Factory
  {
    static auto makeLater() { return Pending{}; }
  };
  return identity(value);
}

template <class F> auto invoke(F factory)
{
  return factory();
}

template <class T> decltype(auto) borrow(net::Promise<T>& value)
{
  return (value);
}

void instantiate()
{
  stage(1);
  choose(true, 1);
  dispatch<false>(1);
  dispatch<true>(1);
  maybeWrap<false>(launchLater());
  relay(launchLater());
  invoke([] { return launchLater(); });
  borrow(current());
}

namespace other
{
  template <class T> struct Promise
  {
  };
  Promise<int> run();
  Pending convertLater(Promise<int>);
} // namespace other

template <class T> T convertLater(T);
template <class T> auto convert(T value)
{
  return convertLater(value);
}
auto converted = convert(other::run());

// The compiler calls these functions by name.
struct promise_type
{
  Pending get_return_object();
  static Pending get_return_object_on_allocation_failure();
  net::Job initial_suspend();
  net::Job final_suspend() noexcept;
  net::Job yield_value(int);
  template <class T> net::Promise<T> await_transform(T);
  // warn: 'get_return_object' must end with 'Later'
  Pending get_return_object(int);
  // warn: 'unhandled' must end with 'Later'
  Pending unhandled();
};

// The base class, or the primary template, chose the name.
template <class T> struct Stage : T
{
  Pending run() override;
  // Any function can be one of the base class.
  Pending close();
};
struct Source
{
};
template <class T> struct Instantiated : T
{
  // warn: 'close' must end with 'Later'
  Pending close();
};
Instantiated<Source> instantiated;
template <class T> struct Loader
{
  static T load();
};
template <> struct Loader<Pending>
{
  static Pending load();
  // warn: 'reset' must end with 'Later'
  static Pending reset();
};

// The arguments choose between a task and another result.
Pending dispatchLater(int);
int dispatchLater(double);
Pending startLater(int);
net::Job startLater(double);
int startLater(int, int);
template <class T> auto relayAll(T value)
{
  return dispatchLater(value);
}
// warn: 'forward' must end with 'Later'
template <class T> auto forward(T value)
{
  return startLater(value);
}
void relays()
{
  relayAll(1);
  relayAll(1.0);
  forward(1);
}
