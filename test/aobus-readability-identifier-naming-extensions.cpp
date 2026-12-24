// SPDX-License-Identifier: MIT

class Account
{
  int m_openCount;
  // warn: must use m_camelCase (m_ prefix)
  int _openCount;
  // warn: should be m_camelCase
  int m_OpenCount;
  // warn: should be m_camelCase
  int m_open_count;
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
