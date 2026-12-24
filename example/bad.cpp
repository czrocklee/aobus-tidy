#include <algorithm>
#include <string_view>
#include <vector>

static_assert(CONSUMER_FLAG == 1);

namespace net
{
  struct Job
  {};
  Job fetchAsync();
} // namespace net

bool accepts(int limit, std::string_view name, std::vector<int> const& values)
{
  if (auto threshold = limit; threshold)
  {
    auto above = [threshold](int value) { return value > threshold; };
    return name.find("test") == 0 && std::ranges::find_if(values, above) != values.end();
  }
  return false;
}
