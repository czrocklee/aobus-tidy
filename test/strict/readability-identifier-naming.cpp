// SPDX-License-Identifier: MIT

struct Cursor
{
  using value_type = bool;
  using iterator_concept = bool;
  using bad_alias = bool; // warn: invalid case style for type alias 'bad_alias'

  void GetAt();
  void await_ready();
  void BadName(); // warn: invalid case style for method 'BadName'
};
