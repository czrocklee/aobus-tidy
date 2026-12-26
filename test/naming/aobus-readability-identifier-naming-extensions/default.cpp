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

class Placeholder
{
public:
  // warn at _: class data members should be private or protected
  int _;
};

struct Summary
{
  int openCount;
  int open_count;
  // warn: '_openCount' should use camelCase without underscore prefix
  int _openCount;
};

struct Mixed
{
  // warn: '_openCount' should use camelCase without underscore prefix
  int _openCount;
  int openCount;

private:
  // warn at _total: struct data members should be public; consider a class for encapsulated state
  int _total;
  int _limit;
};

struct Base
{
protected:
  // warn at _state: consider a class for encapsulated state and review access labels
  unsigned _state : 2;
};

class Exposed
{
public:
  void reset();
  // warn at count: class data members should be private or protected; consider a struct for public data
  int count;
  int _limit;

protected:
  int _total;
  // warn: 'size' must use _camelCase
  int size;
};

#define FIELD(name) int name
struct Layout
{
  // warn: '_flags' should use camelCase without underscore prefix
  int _flags;

protected:
  void reset();

private:
  int : 4;
  static int _counter;
  FIELD(_generated);
};
#undef FIELD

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

public:
  // warn at _data: class data members should be private or protected
  T _data;
};
template class Cell<int>;
template <> class Cell<char>
{
  // warn: 'text' must use _camelCase
  char text;
};
