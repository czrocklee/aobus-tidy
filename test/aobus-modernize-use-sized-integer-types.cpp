// SPDX-License-Identifier: MIT

#include <cstdint>

// warn: prefer explicit sized integer type 'std::int32_t' over 'int'
int count;
std::int32_t size;
extern "C" int external(int value);
extern "C" void send(long* address);
extern "C" int wrapper(int value)
{
  return external(value);
}

// warn: prefer explicit sized integer type 'std::int16_t' over 'short'
short width;
// warn: prefer explicit sized integer type 'std::uint32_t' over 'unsigned int'
unsigned int volume;

struct Reader
{
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'
  virtual int read(
      // warn: prefer explicit sized integer type 'std::uint16_t' over 'unsigned short'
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
  // warn: prefer explicit sized integer type 'std::size_t' over 'unsigned long'
  auto asSize = static_cast<unsigned long>(value);
  auto preserved = static_cast<std::uint32_t>(size);
}

struct Packet
{
  int first;
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'
  int unused;
  int last;

  void send()
  {
    external(first);
    external(last);
  }
};

int main(int argc, char** argv)
{
  int input = 1;
  // warn: prefer explicit sized integer type 'std::int32_t' over 'int'
  int offset = 2;
  // warn: prefer explicit sized integer type 'std::ptrdiff_t' over 'long'
  return external(input) + static_cast<long>(offset);
}
