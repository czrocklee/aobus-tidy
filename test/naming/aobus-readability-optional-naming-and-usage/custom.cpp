// SPDX-License-Identifier: MIT
// option: OptionalPrefix=maybe
// option: IgnoredPrefix=m_

#include <any>
#include <coroutine>
#include <optional>

using Lookup = std::optional<int>;
Lookup lookup();
// warn: std::optional variable 'm_' should start with 'maybe'
void read(Lookup m_);

struct Record
{
  Lookup m_maybeCount;
  Lookup m_MaybeTotal;
  // warn at m_m_MaybeTotal: std::optional member 'm_m_MaybeTotal' should start with 'maybe'
  Lookup m_m_MaybeTotal;
  // warn: std::optional member 'M_maybeCount' should start with 'maybe'
  Lookup M_maybeCount;
  // warn at m_countMaybe: std::optional member 'm_countMaybe' should start with 'maybe'
  Lookup m_countMaybe;
  // warn at m_optCount: std::optional member 'm_optCount' should start with 'maybe'
  Lookup m_optCount;
};

struct Coroutine
{
  struct promise_type
  {
    Coroutine get_return_object();
    std::suspend_never initial_suspend();
    std::suspend_never final_suspend() noexcept;
    void return_void();
    void unhandled_exception();
  };
};

Record makeRecord();
void accept(bool);

bool findPositive(Lookup maybeNext)
{
  // warn: prefer concise boolean conversion for named optional variables and fields
  while (maybeNext.has_value())
  {
    if (*maybeNext > 0)
      break;
    maybeNext = lookup();
  }
  return maybeNext.has_value();
}

template <class T> struct Box
{
  T value;
  // warn: std::optional member 'fixed' should start with 'maybe'
  Lookup fixed;
  // warn: std::optional member 'wrapped' should start with 'maybe'
  std::optional<T> wrapped;
};

Box<Lookup> lookups;
Box<int> numbers;

template <class T> void consume(T input)
{
  auto copy = input;
}

template <class T> bool present(T const& value)
{
  if (value.has_value())
    return true;
  return false;
}

template <class T> bool convert(T const& value, std::optional<T> const& maybeOuter)
{
  // warn: prefer concise boolean conversion for named optional variables and fields
  if (maybeOuter.has_value())
    return static_cast<bool>(value);
  // warn: avoid static_cast<bool> for std::optional
  return static_cast<bool>(maybeOuter);
}

template <class T> void constructed(T input)
{
  // warn: std::optional variable 'copy' should start with 'maybe'
  auto copy = std::optional<T>{input};
  // warn: prefer concise boolean conversion for named optional variables and fields
  if (copy.has_value())
    // warn: avoid static_cast<bool> for std::optional
    accept(static_cast<bool>(copy));

  auto deduced = std::optional{input};
  if (deduced.has_value())
    accept(static_cast<bool>(deduced));
  std::any converted = std::optional<T>{input};
  if (converted.has_value())
    accept(true);
}

template <class T> T state{};
template <class T> bool missing = !state<T>.has_value();
template <class T> bool converted = static_cast<bool>(state<T>);
// warn: prefer concise boolean conversion for named optional variables and fields
template <> bool missing<Lookup> = !state<Lookup>.has_value();

Lookup maybeGlobal;
// warn: prefer concise boolean conversion for named optional variables and fields
template <class T> bool fixed = !maybeGlobal.has_value();

void test(Record const& record, Lookup MaybeKey)
{
  accept(missing<std::any>);
  accept(missing<std::optional<long>>);
  accept(converted<Lookup>);
  accept(converted<int>);
  accept(fixed<int>);
  present(MaybeKey);
  present(std::any{});
  convert(MaybeKey, std::optional<Lookup>{});
  convert(1, Lookup{});
  constructed(MaybeKey);
  constructed(std::any{});
  consume(MaybeKey);
  // warn: std::optional variable 'optKey' should start with 'maybe'
  auto optKey = lookup();
  // warn: prefer concise boolean conversion for named optional variables and fields
  if (MaybeKey.has_value())
  {
  }
  // warn: prefer concise boolean conversion for named optional variables and fields
  if (!record.m_maybeCount.has_value())
  {
  }
  // warn: avoid static_cast<bool> for std::optional
  bool cast = static_cast<bool>(MaybeKey);
  bool present = MaybeKey.has_value();
  accept(record.m_maybeCount.has_value());
  // warn: prefer concise boolean conversion for named optional variables and fields
  int count = (MaybeKey.has_value()) ? *MaybeKey : 0;
  bool available = count ? MaybeKey.has_value() : false;
  // warn: prefer concise boolean conversion for named optional variables and fields
  if (MaybeKey && makeRecord().m_maybeCount.has_value())
  {
  }
  if (MaybeKey && lookup().has_value())
  {
  }
}

// The coroutine keeps an implicit copy of each parameter.
Coroutine ignored(Lookup key) // NOLINT(aobus-readability-optional-naming-and-usage)
{
  co_return;
}
