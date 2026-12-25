// SPDX-License-Identifier: MIT

// The library has no std::filesystem before C++17, but a project can provide one.
namespace std
{
  template <class T> class basic_string
  {
  };
  namespace filesystem
  {
    class path
    {
    public:
      path(basic_string<char> const& text);
    };
  } // namespace filesystem
} // namespace std

void open(std::basic_string<char> const& text)
{
  // warn: std::filesystem::path construction from narrow text has an ambient encoding
  std::filesystem::path file(text);
}
