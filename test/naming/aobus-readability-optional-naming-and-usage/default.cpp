// SPDX-License-Identifier: MIT

#include <array>
#include <optional>
#include <utility>

// warn: std::optional variable 'maybeKey' should start with 'opt'
std::optional<int> maybeKey;
std::optional<int> optKey;
std::optional<int> lookup();

#define HAS_VALUE(value) (value).has_value()
#define AS_BOOL(value) static_cast<bool>(value)
#define PASSTHROUGH(value) (value)

template <class... Values> void capture(Values... values)
{
  auto callback = [... values = values] {};
  callback();
}

struct State
{
  // warn: std::optional member '_keyOpt' should start with 'opt'
  std::optional<int> _keyOpt;
  std::optional<int> _optKey;
};

// This check tests the optional word, not where a field prefix belongs.
class Cache
{
  std::optional<int> optKey;
};

void unused(std::optional<int>, std::optional<int> _);

void prefixed(std::optional<int> _optUser)
{
  auto _optCopy = _optUser;
  // warn: std::optional variable '__optUser' should start with 'opt'
  auto __optUser = _optUser;
  if (_optCopy != std::nullopt && optKey == std::nullopt)
  {
  }
}

struct Result
{
  bool has_value() const;
  explicit operator bool() const;
};

void check(State const& state, std::optional<int> const& optInput, Result result)
{
  capture(optInput, 1);
  if (HAS_VALUE(optInput) && AS_BOOL(optInput))
  {
  }
  // warn: prefer concise boolean conversion for named optional variables and fields
  if (PASSTHROUGH(optInput.has_value()))
  {
  }
  // warn: avoid static_cast<bool> for std::optional
  if (PASSTHROUGH(static_cast<bool>(optInput)))
  {
  }
  // warn: avoid static_cast<bool> for std::optional; use the optional directly in boolean contexts and .has_value() when materializing bool
  bool present = static_cast<bool>(lookup());
  // warn: avoid static_cast<bool> for std::optional
  bool stored = static_cast<bool>(state._optKey);
  bool temporary = lookup().has_value();
  if (result.has_value() && static_cast<bool>(result))
  {
  }
}

// Only a whole word marks an optional.
// warn: std::optional variable 'options' should start with 'opt'
std::optional<int> options;
// warn: std::optional variable 'optical' should start with 'opt'
std::optional<int> optical;
std::optional<int> opt;
std::optional<int> opt2;
std::optional<int> opt_key;
std::optional<int> OPT_KEY;
std::optional<int> OptKey;
constexpr std::optional<int> kOptKey;
constexpr std::optional<int> k_opt_key;
// warn: std::optional variable 'k_' should start with 'opt'
constexpr std::optional<int> k_;
constexpr std::optional<int> _kOptKey;
// warn: std::optional variable '_k_opt_key' should start with 'opt'
constexpr std::optional<int> _k_opt_key;
// warn: std::optional variable 'k__opt_key' should start with 'opt'
constexpr std::optional<int> k__opt_key;
// warn: std::optional variable 'kOptions' should start with 'opt'
constexpr std::optional<int> kOptions;
// warn: std::optional variable 'koptKey' should start with 'opt'
std::optional<int> koptKey;

void take(bool);
void convert()
{
  // warn: avoid casting std::optional to bool; use the optional directly in boolean contexts and .has_value()
  bool functional = bool(optKey);
  // warn: avoid casting std::optional to bool
  bool cstyle = (bool)optKey;
  // warn: avoid casting std::optional to bool
  bool braces = bool{optKey};
  // warn: avoid casting std::optional to bool
  bool negated = !!optKey;
  // warn: avoid casting std::optional to bool
  if (!!optKey)
  {
  }
  // warn: avoid casting std::optional to bool
  take(!(!optKey));
  take(!optKey);
  take(bool(options.has_value()));
  take(!!options.has_value());
}
template <class T> void convertDependent(std::optional<T> const& optInput, T const& input)
{
  // warn: avoid casting std::optional to bool
  bool functional = bool(optInput);
  // warn: avoid casting std::optional to bool
  bool cstyle = (bool)optInput;
  // warn: avoid casting std::optional to bool
  bool braces = bool{optInput};
  // warn: avoid casting std::optional to bool
  bool negated = !!optInput;
  bool unknown = bool(input) || (bool)input || bool{input} || !!input;
}
template void convertDependent(std::optional<bool> const&, bool const&);
template void convertDependent(std::optional<std::optional<int>> const&, std::optional<int> const&);

// The macro also uses the argument where only a bool will do.
#define REQUIRE(condition) \
  do                       \
  {                        \
    if (!(condition))      \
      take(condition);     \
  } while (false)
// An assertion can check and then convert its argument, as in recent versions of glibc.
#define ASSERT(...) ((__VA_ARGS__) ? void(1 ? 1 : bool(__VA_ARGS__)) : void())
#define CONVERT_ONLY(...) take(static_cast<bool>(__VA_ARGS__))
#define REQUIRE_BOTH(condition)     \
  do                                \
  {                                 \
    if ((condition) && (condition)) \
      take(true);                   \
  } while (false)
void expanded(std::optional<int> const& optInput)
{
  REQUIRE(optInput.has_value());
  // warn: prefer concise boolean conversion for named optional variables and fields
  REQUIRE_BOTH(optInput.has_value());
  // warn: prefer concise boolean conversion for named optional variables and fields
  ASSERT(optInput.has_value());
  // warn: prefer concise boolean conversion for named optional variables and fields
  ASSERT(!optInput.has_value() && "message");
  CONVERT_ONLY(optInput.has_value());
}

// The names of bindings are free, as are the names of references.
struct Entry
{
  std::optional<int> optValue;
  int count;
};
void bindings(std::pair<std::optional<int>, int> const& entry)
{
  auto const& [first, second] = entry;
  auto [optFirst, other] = entry;
  auto [value, count] = Entry{};
  auto [element, optNext] = std::array<std::optional<int>, 2>{};
  // warn: prefer concise boolean conversion for named optional variables and fields
  if (optFirst.has_value() && count > 0)
  {
  }
}
