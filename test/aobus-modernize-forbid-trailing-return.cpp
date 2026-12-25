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

// A call of a member function needs this, even if a template has not selected the function yet.
struct Caller
{
  int get(int);
  double get(double);
  template <class U> U generic(U);
  static int count(int);
  static double count(double);
  template <class T> auto overloaded() -> decltype(get(T{}));
  template <class T> auto qualified() -> decltype(Caller::get(T{}));
  template <class T> auto specialized() -> decltype(generic<T>(T{}));
  // warn: use traditional return type syntax$
  template <class T> auto fixed() -> decltype(count(T{}));
};
template <class T> struct GenericCaller
{
  template <class U> U get(U);
  auto call() -> decltype(get(T{}));
};

// A name from a using-declaration is a member too. A written qualifier is enough.
template <class T> struct Inherited : List<T>
{
  using typename List<T>::Node;
  // warn: use traditional return type syntax$
  auto first() -> Node;
};
// warn: use traditional return type syntax and qualify the names of class members
template <class T> auto Inherited<T>::first() -> Node { return {}; }
struct Importing : Outer
{
  using Outer::Nested;
  // warn: use traditional return type syntax$
  auto imported() -> Nested;
  // warn: use traditional return type syntax$
  auto written() -> Outer::Nested;
  // warn: use traditional return type syntax$
  auto alias() -> Outer::Alias;
  struct Inner
  {
    struct Deep
    {
    };
  };
  // warn: use traditional return type syntax$
  auto deep() -> Inner::Deep;
};
// warn: use traditional return type syntax and qualify the names of class members
auto Importing::imported() -> Nested { return {}; }
// warn: use traditional return type syntax$
auto Importing::written() -> Outer::Nested { return {}; }
// warn: use traditional return type syntax$
auto Importing::alias() -> Outer::Alias { return 1; }
// warn: use traditional return type syntax and qualify the names of class members
auto Importing::deep() -> Inner::Deep { return {}; }
