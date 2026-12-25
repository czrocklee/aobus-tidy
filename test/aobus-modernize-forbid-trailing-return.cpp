// SPDX-License-Identifier: MIT

// warn at next: non-lambda function 'next' uses trailing return type
auto next() -> int;
int current();
struct Reader
{
  // warn at read: use traditional return type syntax$
  auto read() const -> int;
  auto copy() const -> decltype(*this);
  auto deduced() const { return 1; }
};
auto get = []() -> int { return 1; };
template <class T> struct Box
{
  T item;
};
Box(int) -> Box<int>;

template <class A, class B> auto add(A a, B b) -> decltype(a + b) { return a + b; }
template auto add(int, int) -> int;
auto box(int n) -> Box<decltype(n)>;
template <class... Ts> auto count(Ts... args) -> decltype(sizeof...(args));
// warn: use traditional return type syntax$
template <class... Ts> auto arity(Ts...) -> decltype(sizeof...(Ts));
// warn: use traditional return type syntax$
auto fromGlobal() -> decltype(current());
// warn: use traditional return type syntax$
template <class T> auto identity(T x) -> T { return x; }

// Outside the class, the leading type needs a qualified name.
struct Outer
{
  struct Nested
  {
  };
  using Alias = int;
  // warn: use traditional return type syntax$
  auto make() -> Nested;
  // warn: use traditional return type syntax$
  auto count() -> Alias;
  // warn: use traditional return type syntax$
  auto copy() -> Outer;
};
// warn: use traditional return type syntax and qualify the names of class members
auto Outer::make() -> Nested { return {}; }
// warn: use traditional return type syntax and qualify the names of class members
auto Outer::count() -> Alias { return 1; }
// warn: use traditional return type syntax$
auto Outer::copy() -> Outer { return {}; }
template <class T> struct List
{
  struct Node
  {
  };
  // warn: use traditional return type syntax$
  auto first() -> Node*;
  // warn: use traditional return type syntax$
  auto self() -> List&;
};
// warn: use traditional return type syntax and qualify the names of class members
template <class T> auto List<T>::first() -> Node* { return nullptr; }
// warn: use traditional return type syntax and qualify the names of class members
template <class T> auto List<T>::self() -> List& { return *this; }

// Parameters of a nested lambda or function type stay in the return type.
// warn: use traditional return type syntax$
auto nested() -> decltype([](int value) { return value; }(1));
// warn: use traditional return type syntax$
auto callback() -> void (*)(int size, decltype(size) other);
auto outer(int n) -> decltype([](int value) { return value; }(n));

// An expression can also name a class member.
struct Sized
{
  static constexpr int kBytes = 2;
  enum
  {
    kCount
  };
  static int size(int);
  static long size(long);
  // warn: use traditional return type syntax$
  auto read() -> decltype(kBytes);
  // warn: use traditional return type syntax$
  auto count() -> decltype(kCount);
  // warn: use traditional return type syntax$
  auto qualified() -> decltype(kBytes);
  // warn: use traditional return type syntax$
  template <class T> auto measure() -> decltype(size(T{}));
};
// warn: use traditional return type syntax and qualify the names of class members
auto Sized::read() -> decltype(kBytes) { return 2; }
// warn: use traditional return type syntax and qualify the names of class members
auto Sized::count() -> decltype(kCount) { return kCount; }
// warn: use traditional return type syntax$
auto Sized::qualified() -> decltype(Sized::kBytes) { return 2; }
// warn: use traditional return type syntax and qualify the names of class members
template <class T> auto Sized::measure() -> decltype(size(T{})) { return {}; }
