// SPDX-License-Identifier: MIT
// option: ClassMemberPrefix=m_

class Account
{
  int m_openCount;
  // warn: must use m_camelCase (m_ prefix)
  int _openCount;
  // warn: should be m_camelCase
  int m_OpenCount;
  // warn: should be m_camelCase
  int m_open_count;
  union
  {
    int m_number;
    double m_fraction;
  };
};

struct Summary
{
  int openCount;
  // warn: should use camelCase without m_ prefix
  int m_openCount;
};

struct WithPrivateMethod
{
  // warn: should use camelCase without m_ prefix
  int m_openCount;

private:
  void reset();
};

struct Encapsulated
{
  int m_openCount;
  int openCount;

private:
  int m_total;
};

class Range
{
  // The fields of an anonymous struct are members of the class.
  struct
  {
    int m_low;
    int m_high;
  };
  struct
  {
    int low;
    // warn: should use camelCase without m_ prefix
    int m_high;
  } m_limits;
};
