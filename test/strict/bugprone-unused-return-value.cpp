// SPDX-License-Identifier: MIT

#include <expected>
#include <mutex>
#include <shared_mutex>
#include <system_error>

// Match the Boost type by name without requiring Boost headers.
namespace boost::system
{
  struct error_code // NOLINT(readability-identifier-naming)
  {
  };
} // namespace boost::system

using Lock = std::unique_lock<std::mutex>;
Lock acquire();
std::lock_guard<std::mutex> guard();
std::scoped_lock<std::mutex> scoped();
std::shared_lock<std::shared_mutex> readLock();
Lock& borrowed();
Lock* current();
std::error_code flush();
std::error_condition condition();
std::errc status();
std::expected<bool, std::errc> readFlag();
boost::system::error_code connectSocket();

int main()
{
  acquire();  // warn: should not be disregarded
  guard();    // warn: should not be disregarded
  scoped();   // warn: should not be disregarded
  readLock(); // warn: should not be disregarded
  borrowed();
  current();
  auto const held = acquire();

  flush();         // warn: should not be disregarded
  condition();     // warn: should not be disregarded
  status();        // warn: should not be disregarded
  readFlag();      // warn: should not be disregarded
  connectSocket(); // warn: should not be disregarded
}
