#include <algorithm>
#include <string_view>
#include <vector>

static_assert(CONSUMER_FLAG == 1);
static_assert(__cplusplus == 202002L);

namespace net
{
  struct Job
  {};
  Job fetchLater();
} // namespace net

bool accepts(int limit, std::string_view name, std::vector<int> const& values)
{
  if (auto threshold = limit; threshold != 0)
  {
    auto above = [threshold](int value) { return value > threshold; };
    return name.starts_with("test") && std::ranges::any_of(values, above);
  }
  return false;
}
