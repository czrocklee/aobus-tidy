// SPDX-License-Identifier: MIT

#include <filesystem>
#include <string>

// warn: make the source encoding explicit
std::filesystem::path name{"caf\xc3\xa9"};
std::filesystem::path ascii{"test"};
std::filesystem::path utf8{u8"test"};
// warn: use u8string() or generic_u8string()
auto text = name.string();

void conversions(std::filesystem::path const& file, std::string const& bytes)
{
  using File = std::filesystem::path;
  using Text = decltype(file.string());
  static_assert(requires { file.generic_string(); File{bytes}; });
  (void)noexcept(File{bytes}.string());
  (void)sizeof(file.string());
  // warn: narrow string conversion has an ambient encoding
  Text encoded = file.generic_string();
  // warn: construction from narrow text has an ambient encoding
  File decoded{bytes};
}

std::string roundTrip(char const* bytes)
{
  using File = std::filesystem::path;
  using Read = decltype([](char const* text) {
    (void)sizeof(File{text});
    // warn: construction from narrow text has an ambient encoding
    return File{text};
  });
  using Print = decltype([](File const& file) {
    using Text = decltype(file.string());
    static_assert(requires { file.generic_string(); });
    // warn: narrow string conversion has an ambient encoding
    return Text{file.string()};
  });
  return Print{}(Read{}(bytes));
}

void captures(char const* bytes)
{
  using File = std::filesystem::path;
  (void)sizeof([file = File{bytes}] { return file; });
  // warn at File: construction from narrow text has an ambient encoding
  auto read = [file = File{bytes}] { return file; };
  (void)read();
}
