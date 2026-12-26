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

class WithFriend
{
  friend class Reader;
public:
  int read();
};

class WithAssertion
{
  static_assert(sizeof(int) > 0);
public:
  void reset();
};

class WithMember
{
  friend void inspect(WithMember const&);
  using Value = int;
  static_assert(sizeof(Value) > 0);
  // The public section needs the alias first.
public:
  Value read();
};

class Types
{
  using Value = int;
public:
  static constexpr Value limit = 10;
};

class Factory
{
public:
  template<class T> static T make();
private:
  struct Helper {};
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

// Only the class can create a token.
class Passkey
{
  struct Token
  {
    explicit Token() = default;
  };

public:
  explicit Passkey(Token);
  static Passkey create() { return Passkey{Token{}}; }

private:
  int value;
};

class Dependencies
{
  static constexpr int kSize = 4;

public:
  int values[kSize];

private:
  enum class State { Idle, Busy };

public:
  auto state() -> State const&;

private:
  enum Flag { On };

public:
  static constexpr auto kDefault = On;

private:
  template <class T> struct Cell
  {
    using Type = T;
  };

public:
  void set(Cell<int>::Type value);

private:
  struct Outer
  {
    struct Inner {};
  };

public:
  void set(Outer::Inner inner);
};

template <class> struct Alloc {};
template <template <class> class> struct Backend {};
class Store
{
  template <class> struct Alloc {};

public:
  // Moving this alias would silently select ::Alloc.
  using Engine = Backend<Alloc>;
};
class IndependentStore
{
  template <class> struct Alloc {};

  // warn: 'public' access section appears after 'private'
public:
  using Engine = Backend<::Alloc>;
  void run() { Backend<Alloc> local; }
};

template <class T> class ConditionalConstructor
{
  using Value = T;

public:
  template <class U> explicit(sizeof(U) != sizeof(Value)) ConditionalConstructor(U);
};
class ConditionalConversion
{
  static constexpr bool kExplicit = true;

public:
  explicit(kExplicit) operator bool() const;
};
template <class T> class IndependentConstructor
{
  using Value = T;

  // warn: 'public' access section appears after 'private'
public:
  template <class U> explicit(sizeof(U) != sizeof(T)) IndependentConstructor(U) noexcept(sizeof(Value) > 0);
};

// The compiler reads these parts after the whole class.
class Deferred
{
  using Value = int;
  static Value next();
  int value;

  // warn: 'public' access section appears after 'private'
public:
  int read(int limit = Value{2}) noexcept(noexcept(next()))
  {
    Value copy = value;
    return copy < limit ? copy : next();
  }
};

// Bodies are compiled in order, so a deduced return type must be known by then.
class Deduced
{
  auto key() const { return value; }
  template <class T> static auto twice(T x) { return x + x; }
  int value;

public:
  bool operator<(Deduced const& other) const { return key() < other.key(); }

private:
  template <class T> static auto square(T x) { return x * x; }

public:
  int area() const { return square(value); }

private:
  auto explicitly() const -> int { return value; }
  // warn: 'public' access section appears after 'private'
public:
  int read() const { return explicitly(); }
};

class Verified
{
  int value;

public:
  static_assert(sizeof(value) == sizeof(int));
};

class Shadowed
{
  using Value = int;
  // warn: 'public' access section appears after 'private'
public:
  using Other = int;
  Other read();
};

// Members are initialized in this order, and destroyed in reverse.
class Ordered
{
  int storage;

public:
  int& view = storage;
  void reset();
};

class Overlaid
{
  int count;

public:
  union
  {
    int number;
    float real;
  };
};

class Statics
{
  int count;
  // warn: 'public' access section appears after 'private'
public:
  static int total;
};

// A later section can move although an earlier one cannot.
class Several
{
  using Value = int;

public:
  Value read();

private:
  void update();
  // warn: 'public' access section appears after 'private'
public:
  int size();
};

class Repeated
{
private:
  using Value = int;

private:
  void update();

public:
  Value read();
};

#define PRIVATE_DATA(type) type* data
#define SIGNALS public: void emit(); private: int id
#define PUBLIC public:
class Widget
{
  PRIVATE_DATA(int);

public:
  int read();
};
class Object
{
  SIGNALS;

public:
  int read();
};
#define IMPORT_TYPES using Word = int
class Note
{
  IMPORT_TYPES;
  int value;

public:
  Word read();
};
class Labelled
{
  int value;
  PUBLIC
  int read();
};

template <class T> class Container
{
  using Value = T;

public:
  Value read() const;

private:
  T value;
};
template <class T> class Holder
{
  T value;
  // warn: 'public' access section appears after 'private'
public:
  T read() const;
};
template class Container<int>;
template class Holder<int>;

// An expression can name a member that is a template or comes from a base class.
struct Codes
{
  static int inherited();
  struct Item;
};
class Queries : Codes
{
private:
  template <int N> static int code();
  template <int N> static constexpr long value = N;
  using Codes::inherited;
  using Codes::Item;

public:
  using Status = decltype(code<0>());
};
class ValueQuery
{
private:
  template <int N> static constexpr long value = N;

public:
  using Type = decltype(value<0>);
};
class InheritedQuery : Codes
{
private:
  using Codes::inherited;

public:
  using Type = decltype(inherited());
};
class InheritedType : Codes
{
private:
  using Codes::Item;

public:
  Item* item();
};
struct Left { template <class> struct Entry {}; };
struct Right { template <class> struct Entry {}; };
class Table : Left, Right
{
  using Left::Entry;

public:
  using Item = Entry<int>;
};
class QualifiedTable : Left, Right
{
  using Left::Entry;

  // warn: 'public' access section appears after 'private'
public:
  using Item = Left::Entry<int>;
};
template <class T> class DependentQuery
{
private:
  static int code(int);
  static long code(long);

public:
  using Status = decltype(code(T{}));
};
class LateQuery
{
private:
  template <int N> static int code();

  // warn: 'public' access section appears after 'private'
public:
  int run() { return code<0>(); }
};

// The order also determines when static data members run their initializers and destructors.
int next();
struct Resource
{
  ~Resource();
};
class Sequence
{
private:
  inline static int first = next();

public:
  inline static int second = next();
};
class Released
{
private:
  inline static Resource first;

public:
  inline static Resource second;
};
template <class T> class DependentSequence
{
private:
  inline static T first{};

public:
  inline static int second = T::next();
};
class Constants
{
private:
  inline static int first = 1;
  static constexpr int kFirst = 1;
  static int defined;
  int value = 0;

  // warn: 'public' access section appears after 'private'
public:
  inline static int second = next();
};

// A friend declaration can also introduce the function that the later section names.
class FriendQueries
{
private:
  friend int helper(FriendQueries const&);
  int value = 1;

public:
  using Result = decltype(helper(*static_cast<FriendQueries const*>(nullptr)));
};
class DeducedFriend
{
private:
  friend auto secret(DeducedFriend const& object) { return object.value; }
  int value = 1;

public:
  int read() const { return secret(*this); }
};
class DeducedFriendTemplate
{
private:
  template <class T> friend auto secret(DeducedFriendTemplate const&, T value) { return value; }

public:
  int read() const { return secret(*this, 1); }
};
class LateFriend
{
private:
  friend int helper(LateFriend const&);
  friend struct Token;

  // warn: 'public' access section appears after 'private'
public:
  int read() const { return helper(*this); }
};
