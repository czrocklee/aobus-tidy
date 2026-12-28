// SPDX-License-Identifier: MIT
// option: Rules=Jthread;ScopedLock;Volatile
// option: IgnoredVolatileRecords=Worker;::hw::Registers;hw::Bank;hw::Alias;hw::Port<int>

#include <array>
#include <chrono>
#include <cstddef>
#include <functional>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#define DISCARD(value) ((void)0)

struct Worker
{
  // warn at worker: prefer std::jthread over std::thread
  std::thread worker;
  volatile int device;
};

namespace hw
{
  struct Registers
  {
    volatile int data[2];
    // warn at count: 'count' is volatile
    static volatile int count;
    void poll()
    {
      // warn at sample: 'sample' is volatile
      volatile int sample = data[0];
    }
    struct Nested
    {
      // warn at flag: 'flag' is volatile
      volatile bool flag;
    };
  };

  template<class T>
  struct Bank
  {
    volatile T data;
  };
  template<>
  struct Bank<int>
  {
    volatile int value;
  };

  template<class T>
  struct Port;
  template<>
  struct Port<int>
  {
    // warn at status: 'status' is volatile
    volatile int status;
  };
  using Alias = Port<int>;
}

namespace app
{
  struct Registers
  {
    // warn at data: 'data' is volatile
    volatile int data[2];
  };
  struct Worker
  {
    // warn at device: 'device' is volatile
    volatile int device;
  };
}

// warn at snapshot: 'snapshot' is volatile
volatile hw::Registers snapshot;
// warn at status: 'status' is volatile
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
  // warn: prefer std::jthread over std::thread for 'tuple'
  std::tuple<int, std::thread> tuple;
  // warn: prefer std::jthread over std::thread for 'variant'
  std::variant<std::monostate, std::vector<std::thread>> variant;
  std::tuple<std::thread&, int> tied;
  std::variant<std::monostate, std::jthread> modernVariant;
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

// A tuple or a variant fixes the type of a thread that it exchanges with other code.
void watchTuple(std::tuple<std::thread, int>& worker);
void unpack(std::tuple<std::thread, int>& tuple, std::variant<std::monostate, std::thread>& variant)
{
  std::thread element{std::move(std::get<0>(tuple))};
  std::thread alternative{std::get<std::thread>(std::move(variant))};
  std::tuple<std::thread, int> watchedTuple;
  watchTuple(watchedTuple);
  std::tuple<std::thread, int> swappedTuple;
  swappedTuple.swap(tuple);
  std::variant<std::monostate, std::thread> movedVariant;
  variant = std::move(movedVariant);
  std::tuple<std::thread, int> watchedElement;
  watch(std::get<0>(watchedElement));
  std::variant<std::monostate, std::thread> watchedAlternative;
  watchAll(std::get_if<1>(&watchedAlternative), 1);
  // These calls name the type.
  std::tuple<std::thread, int> namedElement;
  std::get<std::thread>(namedElement).join();
  std::variant<std::monostate, std::thread> namedAlternative;
  std::get_if<std::thread>(&namedAlternative)->join();
  // warn: prefer std::jthread over std::thread for 'localTuple'
  std::tuple<std::thread, int> localTuple;
  std::get<0>(localTuple).join();
  // warn: prefer std::jthread over std::thread for 'localVariant'
  std::variant<std::monostate, std::thread> localVariant;
  std::get<1>(localVariant).join();
  std::get_if<1>(&localVariant)->join();
}

// Finding a thread in this type must not visit each argument twice per level.
using Level0 = std::pair<int, int>;
using Level1 = std::pair<Level0, Level0>;
using Level2 = std::pair<Level1, Level1>;
using Level3 = std::pair<Level2, Level2>;
using Level4 = std::pair<Level3, Level3>;
using Level5 = std::pair<Level4, Level4>;
using Level6 = std::pair<Level5, Level5>;
using Level7 = std::pair<Level6, Level6>;
using Level8 = std::pair<Level7, Level7>;
using Level9 = std::pair<Level8, Level8>;
using Level10 = std::pair<Level9, Level9>;
using Level11 = std::pair<Level10, Level10>;
using Level12 = std::pair<Level11, Level11>;
using Level13 = std::pair<Level12, Level12>;
using Level14 = std::pair<Level13, Level13>;
using Level15 = std::pair<Level14, Level14>;
using Level16 = std::pair<Level15, Level15>;
using Level17 = std::pair<Level16, Level16>;
using Level18 = std::pair<Level17, Level17>;
using Level19 = std::pair<Level18, Level18>;
using Level20 = std::pair<Level19, Level19>;
using Level21 = std::pair<Level20, Level20>;
using Level22 = std::pair<Level21, Level21>;
using Level23 = std::pair<Level22, Level22>;
using Level24 = std::pair<Level23, Level23>;
using Level25 = std::pair<Level24, Level24>;
using Level26 = std::pair<Level25, Level25>;
using Level27 = std::pair<Level26, Level26>;
using Level28 = std::pair<Level27, Level27>;
using Level29 = std::pair<Level28, Level28>;
using Level30 = std::pair<Level29, Level29>;
using Level31 = std::pair<Level30, Level30>;
using Level32 = std::pair<Level31, Level31>;
using Level33 = std::pair<Level32, Level32>;
using Level34 = std::pair<Level33, Level33>;
using Level35 = std::pair<Level34, Level34>;
using Level36 = std::pair<Level35, Level35>;
using Level37 = std::pair<Level36, Level36>;
using Level38 = std::pair<Level37, Level37>;
using Level39 = std::pair<Level38, Level38>;
using Level40 = std::pair<Level39, Level39>;
extern Level40 nested;

// std::jthread passes a stop_token to a callable that accepts one more argument.
struct Overloaded
{
  void operator()() const;
  void operator()(std::stop_token) const;
  void check() const;
};
struct Optional
{
  void operator()(int value = 0) const;
};
struct FromToken
{
  FromToken(std::stop_token);
};
void run();
void runVariadic(...);
void callables(Overloaded const& overloaded)
{
  std::thread generic{[](auto&&... arguments) {}};
  std::thread selected{overloaded};
  std::thread second{[](auto first, auto... rest) {}, 1};
  std::thread converted{[](FromToken token = std::stop_token{}) {}};
  std::thread variadic{runVariadic};
  std::thread assigned;
  assigned = std::thread{overloaded};
  std::vector<std::thread> stored;
  stored.emplace_back(overloaded);
  std::vector<std::thread> pushed;
  pushed.push_back(std::thread{overloaded});
  // warn: prefer std::jthread over std::thread for 'plain'
  std::thread plain{run};
  // warn: prefer std::jthread over std::thread for 'one'
  std::thread one{[](auto value) {}, 1};
  // warn: prefer std::jthread over std::thread for 'number'
  std::thread number{Optional{}};
  // warn: prefer std::jthread over std::thread for 'method'
  std::thread method{&Overloaded::check, overloaded};
}

// A wrapper of the library passes the stop_token on, together with the arguments that it holds.
struct Holding
{
  void operator()(int*) const;
  void operator()(int*, std::stop_token) const;
  void work();
  void stop(std::stop_token);
  void stop(int);
};
struct Plain
{
  void operator()(int*) const;
};
struct Inherited : Overloaded
{
};
struct Static
{
  static void call();
  static void call(std::stop_token);
  using Function = void (*)(std::stop_token);
  operator Function() const;
  void operator()() const;
};
struct Consuming
{
  void operator()() &&;
  void operator()(std::stop_token) &;
};
template<class T> concept TakesToken = std::is_invocable_v<T, std::stop_token>;
static_assert(TakesToken<decltype(std::bind_front(Holding{}, new int))>);
static_assert(!TakesToken<decltype(std::bind_front(Plain{}, new int))>);
static_assert(TakesToken<Static> && !TakesToken<Consuming>);
void wrappers(Overloaded const& overloaded, Holding& holding, int* number)
{
  std::thread front{std::bind_front(Holding{}, number)};
  std::thread later;
  later = std::thread{std::bind_front(Holding{}, number)};
  std::vector<std::thread> stored;
  stored.emplace_back(std::bind_front(Holding{}, number));
  std::thread reference{std::ref(overloaded)};
  std::thread negated{std::not_fn([](auto... values) { return sizeof...(values) == 0; })};
  std::thread placeholder{std::bind(Overloaded{}, std::placeholders::_1), std::stop_token{}};
  std::thread inherited{Inherited{}};
  std::thread converted{Static{}};
  // warn: prefer std::jthread over std::thread for 'plain'
  std::thread plain{std::bind_front(Plain{}, number)};
  // The stop_token would come first.
  // warn: prefer std::jthread over std::thread for 'direct'
  std::thread direct{Holding{}, number};
  // warn: prefer std::jthread over std::thread for 'method'
  std::thread method{std::bind_front(&Holding::work, &holding)};
  // warn: prefer std::jthread over std::thread for 'function'
  std::thread function{std::function<void()>{overloaded}};
  // warn: prefer std::jthread over std::thread for 'consuming'
  std::thread consuming{Consuming{}};
  // std::bind drops the arguments that have no placeholder.
  // warn: prefer std::jthread over std::thread for 'bound'
  std::thread bound{std::bind(&Holding::work, &holding)};
  // warn: prefer std::jthread over std::thread for 'boundObject'
  std::thread boundObject{std::bind(Holding{}, number)};
}

// Another declaration of std::thread fixes the type of what it exchanges threads with.
// warn: prefer std::jthread over std::thread for 'common'
std::thread common;
void exchange(std::thread& other, std::thread&& input, std::thread*& output, Worker& owner)
{
  std::thread swapped;
  swapped.swap(other);
  std::thread swappedWith;
  other.swap(swappedWith);
  std::thread freelySwapped;
  std::swap(freelySwapped, other);
  std::thread received;
  received = std::move(input);
  std::thread initialized{std::move(input)};
  std::thread fromField{std::move(owner.worker)};
  std::thread fromGlobal = std::move(common);
  std::thread fromFunction = spawn();
  std::thread fromFactory{};
  fromFactory = spawn();
  std::thread pointed;
  output = &pointed;
  std::thread cast;
  other = static_cast<std::thread&&>(cast);
  std::vector<std::thread> filled;
  filled.push_back(std::move(input));
  std::array<std::thread, 1> aggregate{std::move(input)};
}

struct ThreadAccess
{
  std::thread& operator[](int);
  std::thread& operator*();
  void operator[](std::thread&);
};
void exchangeElements(ThreadAccess& external)
{
  std::thread indexed;
  indexed.swap(external[0]);
  std::thread dereferenced;
  (*external).swap(dereferenced);
  std::thread argument;
  external[argument];

  // warn: prefer std::jthread over std::thread for 'workers'
  std::vector<std::thread> workers(2);
  // warn: prefer std::jthread over std::thread for 'first'
  std::thread first;
  first.swap(workers[0]);
  // warn: prefer std::jthread over std::thread for 'second'
  std::thread second;
  auto position = workers.begin();
  ++position;
  (*position).swap(second);
}

template<class Access, class Index>
void exchangeAt(Access& external, std::vector<std::thread>& borrowed, Index index)
{
  std::thread unknown;
  unknown.swap(external[index]);
  std::thread fixed;
  fixed.swap(borrowed[index]);
  // warn: prefer std::jthread over std::thread for 'workers'
  std::vector<std::thread> workers(1);
  // warn: prefer std::jthread over std::thread for 'local'
  std::thread local;
  local.swap(workers[index]);
}
template void exchangeAt(ThreadAccess&, std::vector<std::thread>&, int);

struct ThreadCursor
{
  using value_type = std::thread;
  using difference_type = std::ptrdiff_t;
  using iterator_category = std::bidirectional_iterator_tag;
  using pointer = std::thread*;
  using reference = std::thread&;
  ThreadCursor& operator++();
  ThreadCursor operator++(int);
  ThreadCursor& operator--();
  ThreadCursor operator--(int);
  bool operator==(ThreadCursor const&) const;
  std::thread& operator*() const;
  std::thread* operator->() const;
};
static_assert(std::bidirectional_iterator<ThreadCursor>);
void exchangeAdapted(std::reverse_iterator<ThreadCursor> position)
{
  std::thread external;
  external.swap(*position);
}

void factories(std::thread (*start)(), std::function<std::thread()> const& make, std::function<void()> (*work)())
{
  auto indirect = start();
  indirect.join();
  auto erased = make();
  erased.join();
  std::thread assigned;
  assigned = std::invoke(start);
  assigned.join();
  // Only the task comes from the factory.
  // warn: prefer std::jthread over std::thread for 'local'
  std::thread local{work()};
  local.join();
}

// The library treats these as if std::bind had made them, and std::jthread does not.
struct Task
{
  void operator()() const;
  void operator()(std::stop_token) const;
};
struct Mode
{
  int operator()() const;
  int operator()(std::stop_token) const;
};
struct Placeholder
{
};
template<> struct std::is_bind_expression<Task> : std::true_type
{
};
template<> struct std::is_bind_expression<Mode> : std::true_type
{
};
template<> struct std::is_placeholder<Placeholder> : std::integral_constant<int, 1>
{
};
void consumeMode(int);
void consumeAny(...);
void bindExpressions(int number)
{
  std::thread custom{Task{}};
  std::thread nested{std::bind(consumeMode, Mode{})};
  std::thread deeper{std::bind(consumeMode, std::bind(Mode{}))};
  std::thread twice{std::bind(consumeMode, std::bind([](int mode) { return mode; }, Mode{}))};
  std::thread forwarded{std::bind(consumeAny, Placeholder{}), number};
  // warn: prefer std::jthread over std::thread for 'plain'
  std::thread plain{std::bind(consumeMode, std::bind([](int mode) { return mode; }, number))};
}
// A tuple can hold the callable for the constructor of the thread.
void piecewise(Overloaded const& overloaded)
{
  std::pair<std::thread, int> held{std::piecewise_construct, std::make_tuple(overloaded), std::tuple<>{}};
  std::pair<int, std::thread> referred{
    std::piecewise_construct, std::tuple<>{}, std::forward_as_tuple(std::ref(overloaded))};
  std::vector<std::pair<int, std::thread>> stored;
  stored.emplace_back(std::piecewise_construct, std::tuple{1}, std::tuple{overloaded});
  // warn: prefer std::jthread over std::thread for 'plain'
  std::pair<std::thread, int> plain{std::piecewise_construct, std::make_tuple(run), std::tuple<>{}};
}

// Nothing tells what the callable of a template is.
template<class Callable, class... Arguments>
void inTemplate(Callable callable, void (*function)(Callable), Arguments... arguments)
{
  std::thread parens(callable);
  std::thread braces{callable};
  std::thread packed(callable, arguments...);
  std::thread pack(arguments...);
  std::thread member(Callable::run);
  std::thread wrapped(std::ref(callable));
  std::thread assigned;
  assigned = std::thread(callable);
  std::vector<std::thread> stored;
  stored.emplace_back(callable);
  std::vector<std::thread> made(callable);
  std::thread lambda([callable](auto... values) { callable(values...); });
  // warn: prefer std::jthread over std::thread for 'pointer'
  std::thread pointer(function, callable);
  // warn: prefer std::jthread over std::thread for 'capture'
  std::thread capture([callable] { callable(); });
  // warn: prefer std::jthread over std::thread for 'parameter'
  std::thread parameter([](Callable value) { value(); }, callable);
  // Without an instantiation, run could be a static variadic function.
  std::thread method(&Callable::run, &callable);
}

namespace flags
{
  enum class Bits {};
  Bits operator&(Bits, Bits);
  template<class T> void withBinaryOperator(T& object)
  {
    // warn: prefer std::jthread over std::thread for 'method'
    std::thread method(&T::run, &object);
    std::thread unknown(&object);
  }
  struct Callable
  {
    void run();
    void operator()();
    Callable operator&();
  };
  template void withBinaryOperator(Callable&);

  // As an argument, not the callable, the pointer can select the stop_token overload.
  using Callback = void (*)();
  struct Invoke
  {
    void operator()(Callback) const;
    void operator()(std::stop_token, Callback) const;
  };
  struct Actions { static void run(); };
  static_assert(std::is_invocable_v<Invoke, std::stop_token, decltype(&Actions::run)>);
  template<class T> void passAddress()
  {
    std::thread argument(Invoke{}, &T::run);
    std::vector<std::thread> stored;
    stored.emplace_back(Invoke{}, &T::run);
    // warn: prefer std::jthread over std::thread for 'direct'
    std::thread direct(&T::run);
  }
  template void passAddress<Actions>();

  // A jthread supplies the token and shifts the original argument into the ellipsis.
  struct TokenArgument { operator std::stop_token() const; };
  struct Variadic
  {
    static void run(std::stop_token, ...);
    static constexpr auto& alias = run;
  };
  static_assert(std::is_invocable_v<decltype(&Variadic::run), std::stop_token, TokenArgument>);
  // The definition is instantiated in another translation unit.
  template<class T> requires std::is_invocable_v<decltype(&T::run), std::stop_token, TokenArgument>
  void external(TokenArgument arg)
  {
    std::thread worker(&T::run, arg);
  }
  extern template void external<Variadic>(TokenArgument);

  struct Fixed
  {
    static void run(TokenArgument);
    static constexpr auto& alias = run;
  };
  template<class T> void passToken(TokenArgument arg)
  {
    std::thread variadic(&T::run, arg);
    std::thread reference(&T::alias, arg);
  }
  template void passToken<Variadic>(TokenArgument);
  template void passToken<Fixed>(TokenArgument);

  // A member or hidden friend operator& only becomes visible at instantiation.
  struct TaskAddress
  {
    Overloaded operator&() const;
  };
  struct Job
  {
    void operator()(void*) const;
    void operator()(std::stop_token, void*) const;
  };
  struct RunAddress
  {
    friend Job operator&(RunAddress const&);
  };
  struct Worker
  {
    void run();
    void work();
    static TaskAddress task;
  };
  struct Special : Worker
  {
    static RunAddress run;
  };
  template<class T> void launch(T& object)
  {
    std::thread member(&T::task);
    std::thread mixed(&T::run, &object);
    // warn: prefer std::jthread over std::thread for 'ordinary'
    std::thread ordinary(&T::work, &object);
  }
  template void launch(Worker&);
  template void launch(Special&);

  // A visible unary overload could return a callable that accepts the token.
  Overloaded operator&(Bits);
  template<class T> void withUnaryOperator()
  {
    std::thread task(&T::bits);
  }
} // namespace flags

// With no operator& in scope the template contains a built-in address expression.
template<class T> void runMember(T& object)
{
  // warn: prefer std::jthread over std::thread for 'method'
  std::thread method(&T::run, &object);
}
template void runMember(flags::Worker&);

struct WithObject
{
  void operator()(this WithObject, int);
  void operator()(this WithObject, std::stop_token, int);
};
struct WithConversion
{
  using Function = void (*)(std::stop_token, int);
  operator Function() const;
  void operator()(int) const;
};
static_assert(std::is_invocable_v<WithObject, std::stop_token, int>);
static_assert(std::is_invocable_v<WithConversion, std::stop_token, int>);
template<class T> void dependentArgument(T value)
{
  std::thread explicitObject{WithObject{}, value};
  std::thread converted{WithConversion{}, value};
  // warn: prefer std::jthread over std::thread for 'plain'
  std::thread plain{[](int) {}, value};
}
template void dependentArgument(int);

// Local variables can change together, unless one of them is fixed.
void exchangeLocally(std::thread& other)
{
  // warn: prefer std::jthread over std::thread for 'first'
  std::thread first{run};
  // warn: prefer std::jthread over std::thread for 'second'
  std::thread second{std::move(first)};
  // warn: prefer std::jthread over std::thread for 'third'
  std::thread third;
  third = std::move(second);
  // warn: prefer std::jthread over std::thread for 'workers'
  std::vector<std::thread> workers;
  workers.push_back(std::move(third));
  std::thread one;
  std::thread two;
  two = std::move(one);
  std::vector<std::thread> three;
  three.push_back(std::move(two));
  watch(three.front());
}

using Callback = void (*)(std::thread);
void unnamedParameter(
    // warn: prefer std::jthread over std::thread for an unnamed parameter
    std::thread);

// Another configuration can use the lock.
void asserted(std::mutex& mutex)
{
  std::unique_lock checked{mutex};
#ifdef LOG_LOCKS
  log(checked.owns_lock());
#endif
  {
    std::unique_lock logged{mutex};
    DISCARD(logged.owns_lock());
  }
  // warn: prefer std::scoped_lock over std::unique_lock for 'free'
  std::unique_lock free{mutex};
}

int main()
{
  struct Local
  {
    std::thread worker;
  };
  std::thread worker;
}
