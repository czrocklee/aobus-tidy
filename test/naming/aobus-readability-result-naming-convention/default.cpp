// SPDX-License-Identifier: MIT

#include <array>
#include <coroutine>
#include <cstddef>
#include <expected>
#include <iterator>
#include <type_traits>
#include <utility>

using Answer = std::expected<int, int>;
// warn: std::expected parameter 'answer' must be named 'res' or end with 'Res'
void read(Answer const& answer);
void readAgain(Answer const& readRes);

struct State
{
  // warn: std::expected field '_result' must be named 'res'/'_res' or end with 'Res'
  Answer _result;
  Answer _res;
  Answer _saveRes;
  // warn: std::expected field '_Res'
  Answer _Res;
};

// Field prefix placement belongs to the identifier naming check.
class Cache
{
  Answer res;
};

void prefixed(Answer _res);
void local(Answer _readRes)
{
  auto _res = _readRes;
  // warn: std::expected variable '__res'
  auto __res = _readRes;
  // warn: std::expected variable '_Res_'
  auto _Res_ = _readRes;
}

template <class T> using Reply = std::expected<T, int>;
template <class T> void inspect(Reply<T> const& res)
{
  // warn: std::expected variable 'result' must be named 'res' or end with 'Res'
  Reply<T> result;
  Reply<T> readRes;
}

// warn: std::expected variable 'status'
std::expected<void, int> status;

template <class T> struct Result
{
};
Result<int> answer;

struct Trailing
{
  Answer res_;
  Answer saveRes_;
  // warn: std::expected field 'save_'
  Answer save_;
};

struct Reading
{
  Answer readRes;
  int count;
};
void bindings(std::pair<Answer, int> const& entry, Reading const& reading)
{
  // warn: std::expected variable 'first' must be named 'res' or end with 'Res'
  auto const& [first, second] = entry;
  // warn: std::expected variable 'value' must be named 'res' or end with 'Res'
  auto const& [value, count] = reading;
  auto const& [res, total] = reading;
}

template <class T> struct Reader
{
  Reply<T> load(T const&);
  template <class U> Reply<U> convert(U const&);
  T identity(T const&);

  void run(T const& value)
  {
    // warn: std::expected variable 'loaded'
    auto loaded = this->load(value);
    // warn: std::expected variable 'converted'
    auto converted = this->convert(value);
    // warn: std::expected variable 'implicit'
    auto implicit = load(value);
    auto same = this->identity(value);
  }
};
template struct Reader<int>;
template struct Reader<Reply<int>>;

template <class T> Answer decode(T);
namespace cache
{
  template <class T> struct Key
  {
    friend int decode(Key) { return 0; }
  };
} // namespace cache

template <class T> auto unpack(T input)
{
  auto payload = decode(input);
  return payload;
}
static_assert(std::is_same_v<decltype(unpack(1)), Answer>);
static_assert(std::is_same_v<decltype(unpack(cache::Key<int>{})), int>);

template <class T> auto unpackFixed(T input)
{
  // warn: std::expected variable 'payload'
  auto payload = ::decode(input);
  return payload;
}
static_assert(std::is_same_v<decltype(unpackFixed(cache::Key<int>{})), Answer>);

Answer size(int);
template <class T> auto measure(T const& input)
{
  auto value = size(input);
  return value;
}
static_assert(std::is_same_v<decltype(measure(1)), Answer>);
static_assert(std::is_same_v<decltype(measure(std::array<int, 1>{})), std::size_t>);

// The coroutine keeps an implicit copy of each parameter.
struct Coroutine
{
  struct promise_type
  {
    Coroutine get_return_object();
    std::suspend_never initial_suspend();
    std::suspend_never final_suspend() noexcept;
    void return_void();
    void unhandled_exception();
  };
};
Coroutine ignored(Answer input) // NOLINT(aobus-readability-result-naming-convention)
{
  co_return;
}
