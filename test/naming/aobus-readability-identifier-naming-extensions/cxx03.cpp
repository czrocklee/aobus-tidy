// SPDX-License-Identifier: MIT

class Account
{
  // warn: 'm_openCount' must use _camelCase
  int m_openCount;
  int _openCount;

  union
  {
    int number;
    double fraction;
  };
};

struct WithPrivateMethod
{
  int openCount;
  // warn: '_total' should use camelCase without underscore prefix
  int _total;

private:
  void reset();
};
