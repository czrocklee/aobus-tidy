// SPDX-License-Identifier: MIT

#include <filesystem>
#include <string>
#include <string_view>

struct path
{
  path(char const*);
  std::string string() const;
};

void test(std::string const& text, char const* bytes, std::filesystem::path const& file)
{
  using File = std::filesystem::path;
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{text};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{std::string_view{text}};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{bytes};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{"caf\xc3\xa9"};
  (void)File{"readme.txt"};
  (void)File{u8"café"};
  (void)File{L"readme.txt"};
  (void)File{file};

  // warn: narrow string conversion has an ambient encoding; use encode_filename()
  (void)file.string();
  // warn: narrow string conversion has an ambient encoding; use encode_filename()
  (void)File{"readme.txt"}.generic_string();
  (void)file.string<char8_t>();
  (void)file.generic_string<char8_t>();
  (void)file.u8string();
  (void)file.generic_u8string();
  (void)file.native();
  (void)path{bytes}.string();
}
