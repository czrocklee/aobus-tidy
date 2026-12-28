// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

constexpr std::int32_t kCpp20 = 202002;
static_assert(CONSUMER_FLAG == 1);
static_assert(__cplusplus == kCpp20);

namespace net
{
  struct Job
  {};
  Job fetchLater();
} // namespace net

namespace
{
  [[maybe_unused]] bool accepts(std::int32_t limit, std::string_view name, std::vector<std::int32_t> const& values)
  {
    if (auto const threshold = limit; threshold != 0)
    {
      auto const above = [threshold](std::int32_t value) { return value > threshold; };
      return name.starts_with("test") && std::ranges::any_of(values, above);
    }

    return false;
  }
} // namespace
