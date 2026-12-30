// SPDX-License-Identifier: MIT

#include <cstddef>
#include <cstdint>
#include <type_traits>

// warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
int count;
std::int32_t size;
extern "C" int external(int value);
extern "C" void send(long* address);
extern "C" void send_named(char const* name, long* address);
extern "C" int wrapper(int value)
{
  return external(value);
}

extern "C" int capturedStatus(int status)
{
  return [status] { return status; }();
}

// warn at int: prefer explicit sized integer type 'std::int32_t' over 'int'$
void capture(int status)
{
  auto copy = [status](
      // warn at short: prefer explicit sized integer type 'std::int16_t' over 'short'$
      short offset)
      // warn at int: prefer explicit sized integer type 'std::int32_t' over 'int'$
      -> int
  {
    // warn at int: prefer explicit sized integer type 'std::int32_t' over 'int'$
    struct Result { int value; };
    return Result{status + offset}.value;
  };
  auto reference = [&status] { return status; };
  auto implicit = [=] { return status; };
  // warn at short: prefer explicit sized integer type 'std::int16_t' over 'short'$
  auto init = [code = static_cast<short>(status)] { return code; };
}

void relay(
    // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
    int value,
    int);
void relay(int value,
    // warn: prefer explicit sized integer type 'std::int16_t' over 'short'$
    short flags);
void relay(
    // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
    int flags,
    int value)
{
  external(value);
}
void relay(int value,
    // warn: prefer explicit sized integer type 'std::int16_t' over 'short'$
    short flags)
{
  external(value);
}

struct Sender
{
  void push(long timestamp);
};
void Sender::push(long value) { send(&value); }

// warn: prefer explicit sized integer type 'std::int16_t' over 'short'$
short width;
// warn: prefer explicit sized integer type 'std::uint32_t' over 'unsigned int'$
unsigned int volume;

// warn: prefer explicit sized integer type 'std::uint64_t' over 'unsigned long long'
unsigned long long operator""_kb(
    unsigned long long value)
{
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  int scale = 1024;
  return value * scale;
}

struct Counter
{
  Counter operator++(int);
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  int operator--(
      int);
  Counter operator+(
      // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
      int step) const;
};
struct Cursor {};
Cursor operator++(Cursor&, int);
Cursor operator--(Cursor&, int);

struct Reader
{
  // warn at int: prefer explicit sized integer type 'std::int32_t' over 'int'$
  virtual int read(
      // warn: prefer explicit sized integer type 'std::uint16_t' over 'unsigned short'$
      unsigned short index) = 0;
};
struct Device : Reader
{
  int read(unsigned short index) override;
};

struct Endpoint
{
  long sample;
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long unrelated;
  void flush() { send(&sample); }
};

void transfer()
{
  long value = 0;
  // warn: prefer explicit sized integer types over 'unsigned long' (review external C API compatibility)
  unsigned long size = 0;
  send(&value);
  // warn at unsigned: prefer explicit sized integer types over 'unsigned long' (review external C API compatibility)$
  auto asSize = static_cast<unsigned long>(value);
  auto preserved = static_cast<std::uint32_t>(size);
}

void inspect(char const* begin, char const* end)
{
  std::ptrdiff_t distance = end - begin;
  std::size_t length = static_cast<std::size_t>(distance);
  std::intptr_t first = reinterpret_cast<std::intptr_t>(begin);
  std::uintptr_t last = reinterpret_cast<std::uintptr_t>(end);
  // warn at int: prefer explicit sized integer type 'std::int32_t' over 'int'$
  for (int i = 0; i < length; ++i) {}
}

struct Packet
{
  int first;
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  int unused;
  int last;
  int sequence;

  template<class T>
  void publish(T) { external(sequence); }

  void send()
  {
    external(first);
    external(last);
  }
};

int main(int argc, char** argv)
{
  void (*callback)(int code);
  int input = 1;
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  int offset = 2;
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)$
  return external(input) + static_cast<long>(offset);
}

// warn: 'std::int64_t' over 'long long'
long long ticks;
// warn: 'std::uint64_t' over 'unsigned long long'
auto bits = static_cast<unsigned long long>(ticks);

// Qualifiers, pointers, references and arrays do not hide the integer.
// warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
int const limit = 1;
// warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
const int limitBefore = 1;
// warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
constexpr int kLimit = 1;
// warn: prefer explicit sized integer type 'std::uint32_t' over 'unsigned int'$
unsigned int volatile* const* cursor;
// warn: prefer explicit sized integer type 'std::int16_t' over 'short'$
short (&table)[2] = *new short[1][2];
// warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
long matrix[2][3];
struct Shape
{
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  static constexpr int kSides = 4;
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  int sides[3];
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  int const& at(
      // warn: prefer explicit sized integer type 'std::uint32_t' over 'unsigned int'$
      unsigned int const& index) const;
};
// warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
int Shape::* member;
// warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
auto alias = static_cast<int const&>(count);
char const* text;
std::int32_t const* sized;
extern "C" int* external_pointer(int const* value);

// A C interface can fix the type of any variable that reaches it.
extern "C" void receive(long const* values);
extern "C" int measure(int value);
long lastSample;
// warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
long otherSample;
extern long shared;
void publishGlobals()
{
  send(&lastSample);
  send(&shared);
}
class Recorder
{
  static long _total;
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  static long _count;
  long _history[4];
  int _size;
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  int _measured;

public:
  Recorder()
    : _size{}
    , _measured{measure(_size)}
  {
  }
  static void publish() { send(&_total); }
  void publishFirst() { send(&_history[0]); }
};
long Recorder::_total;
// warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
long Recorder::_count;
struct Sample
{
  long value;
};
void publishSample(Sample& sample) { send(&sample.value); }
template <class T> void publishDependent(T name)
{
  long value = 0;
  long buffer[2]{};
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long rest = 0;
  receive(buffer);
  send_named(name, &value);
}
template void publishDependent(char const*);

template <class T> struct Implementation : T
{
  int read(unsigned short index) override;
};

// A pointer or reference that a C function returns has a fixed type. So do all declarators next to a fixed one.
extern "C" long* borrow();
extern "C" long& cell();
extern "C" long storage;
extern "C" void clear(long* input)
{
  long* slot = input;
  long* address = &storage;
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long copy = *input;
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long local = storage;
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long* localAddress = &local;
  // warn at long*>: prefer explicit sized integer types over 'long' (review external C API compatibility)$
  auto cast = static_cast<long*>(input);
}
struct Borrower
{
  long* direct = borrow();
  long* listed{borrow()};
  long* initialized;
  long* assigned;
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long* other;
  Borrower()
    : initialized{borrow()}
  {
    assigned = borrow();
  }
};
void declarators()
{
  long sent = 0, ordinary = 0;
  send(&sent);
  long left[2]{}, right[2]{};
  receive(left);
  long buffer[8]{};
  send(buffer + 1);
  long reversed[8]{};
  send(1 + reversed);
  long* data = borrow();
  long& entry = *borrow();
  long& reference = cell();
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long value = cell();
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long copied = *borrow(), next = 0;
}

// The overridden function is unknown, but final requires one.
template <class T> struct FinalImplementation : T
{
  int read(unsigned short index) final;
};

// The types of a callback have to match those of the C function.
extern "C" void register_callback(void (*callback)(long* value));
void onValue(long* value) {}
void onEvent(long* value);
void onQuery(
    // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
    long* value);
void registerCallbacks()
{
  register_callback(onValue);
  register_callback(&onEvent);
  register_callback([](long* value) {});
  register_callback(+[](long* value) {});
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  auto unrelated = [](long* value) {};
}

// Parenthesized initialization of a dependent function pointer has no expression type yet.
template<class Result, class Arg, class Callable> void prepare(Callable input)
{
  Result (*callback)(Arg)(input);
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  int count = 0;
}

extern "C" void register_filter(long long (*filter)(long long));
long long indirect(long long value);
long long indirect(long long value) { return value; }
// warn: 'std::int64_t' over 'long long'
long long localFilter(
    // warn: 'std::int64_t' over 'long long'
    long long value) { return value; }

// The return type comes from C, but the function is not a callback.
long* lookup(
    // warn: 'std::int64_t' over 'long long'
    long long key) { return borrow(); }
void installFilter()
{
  auto const filter = &indirect;
  register_filter(filter);
  register_filter([](long long input) -> long long { return input; });
  register_filter(+[](long long input) -> long long { return input; });
  auto const closure = [](long long input) -> long long { return input; };
  auto const pointer = +[](long long input) -> long long { return input; };
  register_filter(closure);
  register_filter(pointer);
  // warn: 'std::int64_t' over 'long long'
  auto const unregistered = +[](long long input)
      // warn: 'std::int64_t' over 'long long'
      -> long long { return input; };
  auto const local = &localFilter;
  auto const read = &lookup;
}

// C fixes the returned callback's signature regardless of where the factory is defined.
using Filter = long long (*)(long long);
using Factory = Filter (*)();
extern "C" void register_factory(Factory);
long long earlyFilter(long long value) { return value; }
long long lateFilter(long long value) { return value; }
Filter earlyFactory() { return earlyFilter; }
Filter lateFactory();
void installFactories()
{
  auto early = &earlyFactory;
  auto late = &lateFactory;
  register_factory(early);
  register_factory(late);
}
Filter lateFactory() { return lateFilter; }

// C requires the result to match, not the factory's own parameters.
long long selectedFilter(long long value) { return value; }
Filter selectFilter(
    // warn: 'std::int64_t' over 'long long'
    long long key) { return selectedFilter; }
extern "C" void publish(long long* address);
long long* take(long long* value) { return value; }
// warn: 'std::int64_t' over 'long long'
long long sample() { return 0; }
void publishResults()
{
  register_filter(selectFilter(1));
  long long value = 0;
  publish(take(&value));
  external(sample());
}

// A pointer or a reference connects the types of its operands.
long* forward() { return borrow(); }
long* forwardAgain()
{
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  auto unrelated = []() -> long* { return nullptr; };
  return forward();
}
// warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
long copy() { return *borrow(); }
void relayAddress(long* address,
    // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
    long* other);
void relayAddress(long* address,
    // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
    long* other)
{
  send(address);
}
struct Relay
{
  long* target;
  explicit Relay(long& initial)
    : target{&initial}
  {
  }
  void publish() { send(target); }
};
void connections()
{
  long value = 0;
  long* address = &value;
  long*& alias = address;
  send(alias);
  long passed = 0;
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long ignored = 0;
  relayAddress(&passed, &ignored);
  long constructed = 0;
  auto relay = Relay{constructed};
  long assigned = 0;
  long* later = nullptr;
  later = &assigned;
  send(later);
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long cast = 0;
  // warn at long*>: prefer explicit sized integer types over 'long' (review external C API compatibility)$
  long* castAddress = reinterpret_cast<long*>(&cast);
  send(castAddress);
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long copied = value;
}

// An address or reference must match the C API. A condition or a by-value operand need not.
extern "C" void adjust(int& value);
void alternatives(
    // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
    int first)
{
  long left = 0;
  long right = 0;
  send(first ? &left : &right);
  long before = 0;
  long after = 0;
  long* selected = first ? &before : &after;
  send(selected);
  long low = 0;
  long high = 0;
  long& entry = first ? low : high;
  send(&entry);
  int lhs = 1;
  int rhs = 2;
  adjust(first ? lhs : rhs);
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long source = 0;
  // warn at long*>: prefer explicit sized integer types over 'long' (review external C API compatibility)$
  send(first ? static_cast<long*>(&source) : nullptr);
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  int one = 1;
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  int two = 2;
  external(first ? one : two);
  int copy = first ? one : two;
  external(copy);
}

// A template parameter stands for a different type in each call.
template <class T> T& pick(T& left, T& right) { return left; }
void picks()
{
  long sent = 0, other = 0;
  long& target = pick(sent, other);
  send(&target);
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long left = 0;
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long right = 0;
  pick(left, right) = 1;
}
