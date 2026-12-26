// SPDX-License-Identifier: MIT

class Item
{
  // warn: must use _camelCase
  int m_size;
  int _size;
};

class Spelled
{
  // warn: 'open' must use _camelCase (underscore prefix)
  int open;
  // warn: '_Open' should be _camelCase after the underscore
  int _Open;
  // warn: '_open_count' should be _camelCase after the underscore
  int _open_count;
  int : 4;
  int _;
  static int total;
};

struct Summary
{
  int openCount;
  int open_count;
  // warn: '_openCount' should use camelCase without underscore prefix
  int _openCount;
};

struct Encapsulated
{
  int _openCount;
  int openCount;

private:
  int _total;
};

union Number
{
  int _integer;
  double fraction;
};

class Range
{
  struct
  {
    int _low;
    int _high;
  };
  struct
  {
    // warn: '_width' should use camelCase without underscore prefix
    int _width;
  } _size;
};

template <class T> class Cell
{
  // warn: 'value' must use _camelCase
  T value;
  T _next;
};
template class Cell<int>;
template <> class Cell<char>
{
  // warn: 'text' must use _camelCase
  char text;
};
