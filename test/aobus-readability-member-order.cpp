// SPDX-License-Identifier: MIT

class Record
{
private:
  int value;
  // warn: 'public' access section appears after 'private'
public:
  int read();
};

class ImplicitPrivate
{
  int value;
  // warn: 'protected' access section appears after 'private'
protected:
  int read();
};

struct Reordered
{
  int value;

protected:
  int read();
  // warn: 'public' access section appears after 'protected'
public:
  int count();
};

class Item
{
public:
  int read();

protected:
  void reset();

private:
  int value;
};
