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

namespace outer
{
  struct Item
  {
  };
  namespace exports
  {
    // Qualified lookup in exports follows the directive.
    using namespace outer;
  } // namespace exports
  inline namespace v1
  {
    using namespace outer;
  } // namespace v1
  namespace
  {
    // warn: redundant 'using namespace outer'
    using namespace outer;
  } // namespace
  extern "C++"
  {
    // warn: redundant 'using namespace outer'
    using namespace outer;
  }
} // namespace outer
outer::exports::Item item;
outer::v1::Item versioned;

// A directive also applies those of the namespace that it names.
namespace transitive
{
  namespace near
  {
    namespace exact
    {
      constexpr int pick(int) { return 1; }
    } // namespace exact
    constexpr int pick(long) { return 2; }
  } // namespace near
  namespace far
  {
    constexpr int pick(int) { return 3; }
  } // namespace far
  using namespace near::exact;
  namespace near
  {
    constexpr int direct() { return pick(0); }
    constexpr int followed()
    {
      using namespace transitive;
      return pick(0);
    }
    static_assert(direct() == 2 && followed() == 1);
  } // namespace near
  namespace
  {
    namespace hidden
    {
      constexpr int choose(int) { return 1; }
    } // namespace hidden
    constexpr int choose(long) { return 2; }
  } // namespace
  using namespace hidden;
  namespace
  {
    using namespace transitive;
    constexpr int chosen() { return choose(0); }
    static_assert(chosen() == 1);
  } // namespace
} // namespace transitive
namespace separate
{
  namespace near
  {
    constexpr int pick(long) { return 2; }
  } // namespace near
  namespace far
  {
    constexpr int pick(int) { return 3; }
  } // namespace far
  using namespace far;
  using namespace transitive::far;
  namespace near
  {
    constexpr int followed()
    {
      // warn: redundant 'using namespace separate'
      using namespace separate;
      return pick(0);
    }
    static_assert(followed() == 2);
  } // namespace near
} // namespace separate
