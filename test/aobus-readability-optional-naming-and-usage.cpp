// SPDX-License-Identifier: MIT

#include <optional>

using Lookup = std::optional<int>;
Lookup lookup();

struct Record
{
  Lookup m_maybeCount;
  Lookup m_m_MaybeTotal;
  // warn: std::optional member 'm_countMaybe' should start with 'maybe'
  Lookup m_countMaybe;
  // warn: should start with 'maybe' to indicate it is optional
  Lookup m_optCount;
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

template <class T> void consume(T input)
{
  auto copy = input;
}

void test(Record const& record, Lookup MaybeKey)
{
  consume(MaybeKey);
  // warn: should start with 'maybe' to indicate it is optional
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
