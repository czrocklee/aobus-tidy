// SPDX-License-Identifier: MIT
// option: SourceRoots=["@FIXTURE_DIR@/..", "@FIXTURE_DIR@"]
// option: ExcludedPathPattern=.*
// option: IncludedPathPattern=^[^/]+\.cpp$
// option: ConstructionAdvice=use decode_filename()
// option: ConversionAdvice=use encode_filename()

#include <filesystem>
#include <iterator>
#include <istream>
#include <locale>
#include <string>
#include <string_view>
#include <vector>

struct path
{
  path(char const*);
  std::string string() const;
};

void test(std::string const& text, char const* bytes, std::filesystem::path const& file)
{
  using File = std::filesystem::path;
  // warn at File: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{text};
  // warn at File: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{std::string_view{text}};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{bytes};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{"caf\xc3\xa9"};
  (void)File{"readme.txt"};
  (void)File{std::string("readme.txt")};
  (void)File{std::string_view{"readme.txt"}};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{std::string("warning: caf\xc3\xa9")};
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

std::string_view constexpr kName = "readme.txt";
constexpr char kArray[] = "readme.txt";
constexpr char const* kPointer = "readme.txt";
std::string const kString{"readme.txt"};
constexpr std::string_view kOther = "caf\xc3\xa9";
char const* mutablePointer = "readme.txt";
struct Names
{
  static constexpr std::string_view kFile = "readme.txt";
};

void asciiText(bool ready, char const* bytes)
{
  using namespace std::literals;
  using File = std::filesystem::path;
  (void)File{"readme.txt"sv};
  (void)File{"readme.txt"s};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{"caf\xc3\xa9"sv};
  (void)File{ready ? "a.txt" : "b.txt"};
  (void)File{ready ? "a.txt"sv : std::string_view{"b.txt"}};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{ready ? "a.txt" : bytes};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{ready ? "a.txt" : "caf\xc3\xa9"};
  (void)File{kName};
  (void)File{kArray};
  (void)File{kPointer};
  (void)File{kString};
  (void)File{Names::kFile};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{kOther};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{mutablePointer};
  char const local[] = "readme.txt";
  (void)File{local};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{std::string{"readme.txt", 3}};
}

// The native text of a path has the encoding of a path.
void nativeText(std::filesystem::path const& file, std::string const& text)
{
  using File = std::filesystem::path;
  (void)File{file.native()};
  (void)File{file.c_str()};
  (void)File{file.native().c_str()};
  (void)File{std::basic_string_view<File::value_type>{file.native()}};
  (void)File{File::string_type{file.native()}};
  (void)File{file.native().begin(), file.native().end()};
  (void)File{File::string_type{file}};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{text.c_str()};
  // warn at File: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{
#ifdef _WIN32
    text + text
#else
    file.native() + text
#endif
  };
}

#ifndef _LIBCPP_VERSION // Not implemented there.
// The locale states the encoding.
void withLocale(std::string const& text, std::locale const& encoding)
{
  using File = std::filesystem::path;
  (void)File{text, encoding};
  (void)File{text.begin(), text.end(), encoding};
}
#endif

void iterators(std::string const& text, std::istream& input, std::u8string const& utf8, std::vector<char> const& bytes)
{
  using File = std::filesystem::path;
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{text.begin(), text.end()};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{text.data(), text.data() + 1};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{bytes.rbegin(), bytes.rend()};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
  (void)File{utf8.begin(), utf8.end()};
}

// Only the standard string classes keep the text of their only argument.
struct Lookup
{
  char const* key;
  operator std::string() const { return "caf\xc3\xa9"; }
};
struct Decoded
{
  explicit Decoded(char const* text);
  operator std::string_view() const;
};
void converted(bool ready)
{
  using File = std::filesystem::path;
  std::string const text = Lookup{"id"};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{text};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{std::string{Lookup{"id"}}};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{std::string_view{Decoded{"id"}}};
  constexpr auto first = "a.txt";
  constexpr auto second = first;
  (void)File{ready ? first : second};
  (void)File{ready ? first : first};
}

// An iterator can return a proxy for each character.
template <class T> struct Proxy
{
  T value;
  operator T() const { return value; }
};
template <class T> struct ProxyIterator
{
  using value_type = T;
  using iterator_category = std::input_iterator_tag;
  using difference_type = std::ptrdiff_t;
  using reference = Proxy<T>;
  using pointer = void;
  T const* position;
  Proxy<T> operator*() const { return {*position}; }
  ProxyIterator& operator++()
  {
    ++position;
    return *this;
  }
  ProxyIterator operator++(int) { return {position++}; }
  bool operator==(ProxyIterator const&) const = default;
};
struct DerivedIterator : ProxyIterator<char>
{
  DerivedIterator& operator++();
  DerivedIterator operator++(int);
  Proxy<char> operator*() const;
};
struct InheritedIterator : ProxyIterator<char>
{
  InheritedIterator& operator++();
  InheritedIterator operator++(int);
};
static_assert(std::input_iterator<InheritedIterator>);
void proxies(char const* text, char8_t const* utf8)
{
  using File = std::filesystem::path;
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{ProxyIterator<char>{text}, ProxyIterator<char>{text}};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{DerivedIterator{text}, DerivedIterator{text}};
  // warn: construction from narrow text has an ambient encoding; use decode_filename()
  (void)File{InheritedIterator{text}, InheritedIterator{text}};
  (void)File{ProxyIterator<char8_t>{utf8}, ProxyIterator<char8_t>{utf8}};
}

// The template decides which text it handles, so no replacement fits each instantiation.
template <class Char> std::basic_string<Char> toText(std::filesystem::path const& input) { return input.string<Char>(); }
template <class Text> std::filesystem::path toPath(Text const& text) { return std::filesystem::path{text}; }
template <class Text> std::filesystem::path convertToPath(Text const& text) { return text; }
template <class T> void fixedInTemplate(T value, std::string const& text, std::filesystem::path const& input)
{
  // warn: construction from narrow text
  auto constructed = std::filesystem::path{text};
  // warn: construction from narrow text
  std::filesystem::path copied = text;
  // warn: narrow string conversion
  auto name = input.string();
}
void instantiatePaths(std::filesystem::path const& input, char const* suffix)
{
  toText<char>(input);
  toText<wchar_t>(input);
  toPath(std::string{"a"} + suffix);
  toPath(std::u8string{});
  convertToPath(std::string(1, 'a'));
  fixedInTemplate(1, "a", input);
}
