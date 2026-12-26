// SPDX-License-Identifier: MIT

#include <string>
#include <string_view>

struct Index
{
  int find(char const*) const;
  bool starts_with(char const*) const;
};

struct Key
{
  operator std::string_view() const;
  operator char const*() const;
};

struct Derived : std::string
{
  bool starts_with(char) const = delete;
};

#if __cplusplus >= 202002L
template <typename T>
concept HasPrefixTest = requires(std::string s, T t) { s.starts_with(t); };
static_assert(!HasPrefixTest<Key>);
#endif

struct ShortTraits : std::char_traits<char>
{
  static constexpr std::size_t length(char const* p) { return *p == '\0' ? 0 : 1; }
};

#define IS_PREFIX(s) (s.find("abc") == 0)

void test(std::string const& s, std::u16string_view wide, Index index, std::size_t n, char const* key)
{
  constexpr std::size_t start = 0;
  // warn at s: use starts_with() member instead of find == 0
  (void)(s.find('a') == 0);
  // warn at 0: use !starts_with() member instead of find != 0
  (void)(0 != s.find("abc", start));
  // warn: use starts_with() member instead of find == 0
  (void)(s.find("abc", 2 - 2, 3) == 0);
  // warn: use !starts_with() member instead of find != 0
  (void)(wide.find(u"abc", std::size_t{0}, 3) != 0);

  // warn: use starts_with() member instead of find == 0
  (void)(s.find(std::string_view{"abc"}) == 0);
  // warn: use starts_with() member instead of find == 0
  (void)(s.find(s) == 0);
  (void)(s.find(Key{}) == 0);
  (void)(s.find("abc", 0, 2) == 0);
  (void)(s.find("abc", 0, 4) == 0);
  (void)(s.find("abc", 0, n) == 0);
  (void)(s.find(key, 0, 3) == 0);
  (void)(s.find("abc", 1) == 0);
  (void)(s.find("abc", n) == 0);
  (void)(s.find("a\0b", 0, 3) == 0);
  (void)(wide.find(u"a\0b", 0, 3) != 0);
  (void)(index.find("abc") == 0);
  (void)IS_PREFIX(s);
  (void)(s.find("abc") == 0); // NOLINT(aobus-modernize-use-starts-with)
}

void receivers(Derived const& derived, std::string const* base, int& offset)
{
  (void)(derived.find('a') == 0);
  // warn: use starts_with() member instead of find == 0
  (void)(base->find('a') == 0);
  (void)(base->find("a", (++offset, 0)) == 0);
  (void)(base->find("abc", 0, (++offset, 3)) == 0);
}

constexpr auto text = std::string_view{"a"};
static_assert(text.find("a\0b", 0, 3) != 0);

template <std::size_t Count> constexpr bool prefix(std::string_view s)
{
  return s.find("abc", 0, Count) == 0;
}
static_assert(prefix<1>(text));
static_assert(!prefix<3>(text));

template <std::size_t Offset, std::size_t Count, class Text>
void explicitArguments(std::string_view s, Text const& other)
{
  // warn: use starts_with() member instead of find == 0
  (void)(s.find('a', 0) == 0);
  // warn: use !starts_with() member instead of find != 0
  (void)(s.find("abc", 0, 3) != 0);
  (void)(s.find('a', Offset) == 0);
  (void)(s.find("abc", 0, Count) != 0);
  (void)(other.find('a', 0) == 0);
}
template void explicitArguments<0, 3>(std::string_view, std::string_view const&);

// The empty pack uses the default position; it cannot justify the explicit position in the other instantiation.
template <std::size_t... Position> bool packedPosition(std::string_view s)
{
  return s.find("ab", Position...) == 0;
}
template bool packedPosition<>(std::string_view);
template bool packedPosition<0>(std::string_view);

template <std::size_t N> void dependent(std::string const& s)
{
  (void)(s.find("ab", true ? 0 : N) == 0);
  (void)(s.find("ab", 0, true ? 2 : N) == 0);
}

template <class Text, class Needle> bool begins(Text const& input, Needle const& key)
{
  // warn: use starts_with() member instead of find == 0
  return input.find(key) == 0;
}
template bool begins(std::string const&, char const&);
template bool begins(std::string_view const&, std::string_view const&);

auto matches = [](auto const& input)
{
  // warn: use !starts_with() member instead of find != 0
  return 0 != input.find("needle");
};
auto matched = matches(text);

template <class Needle> bool custom(std::string const& input, Needle const& key)
{
  return input.find(key) == 0;
}
template bool custom(std::string const&, Key const&);

template <std::size_t Offset> bool at(std::string_view input)
{
  return input.find('x', Offset) == 0;
}
template bool at<0>(std::string_view);
template bool at<1>(std::string_view);

constexpr auto shortText = std::basic_string_view<char, ShortTraits>{"a", 1};
static_assert(shortText.find("abc", 0, 3) != 0);
#if __cplusplus >= 202002L
static_assert(text.starts_with("a\0b"));
static_assert(shortText.starts_with("abc"));
#endif

#if __cplusplus >= 202002L
template <typename T>
concept HasCountedPrefixTest = requires(std::string s, char const* p, T n) { s.starts_with({p, n, n}); };
static_assert(!HasCountedPrefixTest<std::size_t>);
#endif

#define CHECK(condition) static_cast<void>((condition) ? 0 : 1)
#define AT_START(position) CHECK(position == 0)
#define EQUAL(a, b) CHECK((a) == (b))

void written(std::string const& s, std::string_view view, char const* key, std::size_t n)
{
  // A string is constructed here, but starts_with() takes a string_view, a character or a pointer.
  (void)(s.find({key, n, n}) == 0);
  (void)(s.find({3, 'x'}) == 0);
  (void)(s.find({'a', 'b'}) == 0);
  // warn: use starts_with() member instead of find == 0
  (void)(s.find(std::string{key, n}) == 0);
  // warn: use starts_with() member instead of find == 0
  (void)(s.find(std::string(3, 'x')) == 0);

  // warn: use starts_with() member instead of find == 0
  CHECK(s.find("abc") == 0);
  // warn: use !starts_with() member instead of find != 0
  CHECK(0 != view.find('a'));
  AT_START(s.find("abc"));
  EQUAL(s.find("abc"), 0);
}

#if __cplusplus >= 202002L
constexpr bool evaluated(std::string_view view)
{
  return view.find('x', std::is_constant_evaluated() ? 1 : 0) == 0;
}
static_assert(!evaluated("x"));
#endif

// Some other string has no starts_with().
struct Rope
{
  std::size_t find(char const*) const;
};
template<class Text>
bool isPrefixed(Text const& text)
{
  return text.find("abc") == 0;
}
template<class Text>
bool isPrefixedText(Text const& text)
{
  // warn: use starts_with() member instead of find == 0
  return text.find("abc") == 0;
}
template<class... Text>
bool allPrefixed(Text const&... texts)
{
  return ((texts.find("abc") == 0) && ...);
}
template<class... Text>
bool allPrefixedStrings(Text const&... texts)
{
  // warn: use starts_with() member instead of find == 0
  return ((texts.find("abc") == 0) && ...);
}
bool prefixes(std::string const& text, std::string_view view, Rope const& rope)
{
  return isPrefixed(text) || isPrefixed(rope) || isPrefixedText(text) || isPrefixedText(view) ||
         allPrefixed(text, rope) || allPrefixedStrings(text, view);
}
