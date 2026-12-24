// SPDX-License-Identifier: MIT

namespace lib
{
  // warn: redundant 'using namespace lib'
  using namespace lib;
} // namespace lib
namespace other
{
  using namespace lib;
}

namespace api = lib;
namespace lib::detail
{
  void run()
  {
    // warn: redundant 'using namespace lib'
    using namespace api;
    using namespace other;
  }
} // namespace lib::detail
