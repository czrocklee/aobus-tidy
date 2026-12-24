// SPDX-License-Identifier: MIT

#include <optional>

// warn: should start with 'opt' to indicate it is optional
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
  // warn: use the optional directly in boolean contexts and .has_value() when materializing bool
  bool present = static_cast<bool>(lookup());
  // warn: avoid static_cast<bool> for std::optional
  bool stored = static_cast<bool>(state._optKey);
  bool temporary = lookup().has_value();
  if (result.has_value() && static_cast<bool>(result))
  {
  }
}
