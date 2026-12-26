// SPDX-License-Identifier: MIT

#include <algorithm>
#include <coroutine>
#include <cstdint>
#include <expected>
#include <iterator>
#include <optional>
#include <string_view>
#include <vector>

using ReadResult = std::expected<std::int32_t, bool>;

struct Packet
{
  std::optional<std::int32_t> optCount;
  ReadResult readRes;

private:
  void reset();
};

class Base
{
public:
  void reset();

protected:
  std::optional<std::int32_t> _optCount;
  ReadResult _res;
  std::int32_t _read_count{}; // NOLINT(aobus-readability-identifier-naming-extensions)

private:
  std::int32_t write_count{}; // NOLINT(aobus-readability-identifier-naming-extensions)
};

struct Awaiter
{
  bool await_ready() const;
  void await_suspend(std::coroutine_handle<>);
  void await_resume();
};

struct Task
{
  struct promise_type
  {
    Task get_return_object();
    std::suspend_never initial_suspend();
    std::suspend_never final_suspend() noexcept;
    void return_void();
    void unhandled_exception();
  };
};

struct Cursor
{
  using iterator_concept = std::input_iterator_tag;
  std::int32_t operator*() const;
  friend std::int32_t iter_move(Cursor);
};

std::optional<std::int32_t> readCount();

namespace
{
  std::int32_t countOrZero()
  {
    if (auto const optCount = readCount())
    {
      return *optCount;
    }

    return 0;
  }

  Task run()
  {
    co_await Awaiter{};
  }

  bool hasTag(std::string_view text)
  {
    return text.find("a\0b", 0, 3) == 0;
  }

  using Bytes = std::vector<std::uint8_t>;
  void stripPadding(Bytes& data)
  {
    data.erase(std::remove<Bytes::iterator, std::uint8_t>(data.begin(), data.end(), -1), data.end());
  }
} // namespace

int main()
{
  auto const work = []() {}; // NOLINT(aobus-modernize-lambda-params)
  work();
}
