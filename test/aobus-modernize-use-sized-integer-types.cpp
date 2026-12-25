// SPDX-License-Identifier: MIT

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
  // warn at unsigned: prefer explicit sized integer type 'std::size_t' over 'unsigned long'$
  auto asSize = static_cast<unsigned long>(value);
  auto preserved = static_cast<std::uint32_t>(size);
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
  void (*callback)(
      // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
      int code);
  int input = 1;
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'$
  int offset = 2;
  // warn: prefer explicit sized integer type 'std::ptrdiff_t' over 'long'$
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
  long& reference = cell();
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long value = cell();
  // warn: prefer explicit sized integer types over 'long' (review external C API compatibility)
  long copied = *borrow(), next = 0;
}
