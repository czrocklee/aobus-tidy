// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors
// option: ResultTypes=net::Outcome;net::Status
// option: ShortName=out
// option: Suffix=Outcome
// option: MemberPrefix=m_

#include <type_traits>

namespace net
{
  template <class T> struct Outcome
  {
  };
  struct Status
  {
  };
  template <class T> using Reply = Outcome<T>;
} // namespace net

using Response = net::Reply<int>;
struct State
{
  // warn at res: net::Outcome field 'res' must be named 'out'/'m_out' or end with 'Outcome'
  Response res;
  Response out;
  Response m_out;
  Response fetchOutcome;
  Response m_fetchOutcome;
  Response m_m_fetchOutcome;
  // warn: net::Outcome field 'm_m_out'
  Response m_m_out;
  // warn: net::Outcome field 'M_out'
  Response M_out;
  // warn: net::Outcome field 'm_Outcome'
  Response m_Outcome;
  // warn at Outcome: net::Status field 'Outcome' must be named 'out'/'m_out' or end with 'Outcome'
  net::Status Outcome;
  // warn: net::Outcome field 'reference'
  Response& reference;
  Response const& inputOutcome;
  Response* ptr;
};

// warn: net::Status parameter 'result' must be named 'out' or end with 'Outcome'
void check(net::Status const& result);
// warn: net::Outcome parameter 'borrowed'
void borrow(Response& borrowed, Response& out);
// warn: net::Outcome parameter 'moved'
void consume(Response&& moved, Response&& movedOutcome);
void unnamed(Response, net::Status const&);

void references(Response& out)
{
  // warn: net::Outcome variable 'borrowed' must be named 'out' or end with 'Outcome'
  auto& borrowed = out;
  // warn: net::Outcome variable 'immutable'
  auto const& immutable = borrowed;
  auto&& aliasOutcome = immutable;
  auto pointer = &borrowed;
  // warn: net::Status variable 'status'
  auto status = net::Status{};
}

namespace other
{
  template <class T> struct Outcome
  {
  };
  struct Status
  {
  };
  Outcome<int> reply;
  Status status;
  template <class T> struct Wrapper
  {
  };
  Wrapper<Response> nested;
} // namespace other

// Written result types are checkable without instantiating the template.
template <class T> struct Pending
{
  // warn: net::Outcome field 'pending'
  net::Outcome<T> pending;
  net::Reply<T> pendingOutcome;
};

template <class T>
void inspect(
    // warn: net::Outcome parameter 'input'
    net::Reply<T> const& input, net::Outcome<T> const& inputOutcome)
{
  // warn: net::Outcome variable 'local'
  net::Outcome<T> local;
  net::Reply<T> localOutcome;
}

template <class T> struct Storage
{
  T value;
  // warn: net::Outcome field 'invalid'
  net::Reply<T> invalid;
  net::Outcome<T> m_out;
};

template <class T> net::Reply<T> read(T);
template <class T> T identity(T);

template <class T> void decode(T obj)
{
  // warn: net::Outcome variable 'invalid'
  net::Reply<T> invalid;
  // warn: net::Outcome variable 'constructed'
  auto constructed = net::Outcome<T>{};
  auto constructedOutcome = net::Reply<T>{};

  // Only the named reader has a result contract independent of T.
  T local = obj;
  auto copy = obj;
  auto forwarded = identity(obj);
  // warn: net::Outcome variable 'response'
  auto response = read(obj);
  // warn: net::Outcome variable 'reference'
  auto const& reference = read(obj);
  auto readOutcome = read(obj);

  auto callback = [](auto input)
  {
    // warn: net::Outcome variable 'nested'
    auto nested = read(input);
    auto arbitrary = input;
  };
  callback(obj);
}

template <class Callable> void invoke(Callable callable)
{
  auto arbitrary = callable();
}

namespace extension
{
  struct Token
  {
  };
  Response select(Token);
} // namespace extension

int select(int);
template <class T> void byLookup(T input)
{
  // Only ADL introduces the result-returning overload, not the source lookup set.
  auto selected = select(input);
}

namespace api
{
  Response load(int);
  int load(double);
} // namespace api

template <class T, class U> void byOverload(T key, U index)
{
  auto loaded = api::load(key);
  auto number = api::load(index);
}

template <class T> struct Factory
{
  static T load(int);
  static T load(double);
};
template <> Response Factory<Response>::load(int);

template <class T> void bySpecialization(T key)
{
  // warn: net::Outcome variable 'reply'
  auto reply = Factory<Response>::load(key);
}

template <class T> T stored{};
// warn: net::Status variable 'stored'
template <> net::Status stored<net::Status>{};

void instantiate()
{
  bySpecialization(1);
  bySpecialization(2.0);
  decode(stored<Response>);
  byOverload(1, 2.0);
  // warn: net::Outcome variable 'value'
  auto value = Response{};
  decode(value);
  decode(1);
  Storage<Response> state;
  Storage<double> otherState;
  invoke([] { return Response{}; });
  invoke([] { return 1; });
  byLookup(1);
  byLookup(extension::Token{});
}

void callbacks()
{
  auto generic = [](auto value,
                    // warn: net::Outcome parameter 'input'
                    Response const& input)
  {
    // warn: net::Outcome variable 'decoded'
    auto decoded = read(value);
    auto decodedOutcome = read(value);
    auto copy = value;
  };
  generic(1, Response{});
  generic(Response{}, Response{});

  // warn: net::Outcome parameter 'payload'
  auto concrete = [](Response payload)
  {
    // warn: net::Outcome variable 'local'
    auto local = payload;
  };
  concrete(Response{});

  auto passthrough = [](auto value) { return value; };
  // The lambda parameter is generic, but this call site has a concrete result type.
  // warn: net::Outcome variable 'returned'
  auto returned = passthrough(Response{});
  static_assert(std::is_same_v<decltype(returned), Response>);
}

// The arguments choose between a result and another type.
Response make(int);
int make(double);
Response parse(int);
net::Status parse(double);
int parse(int, int);
template <class T> void produce(T input)
{
  auto value = make(input);
  // warn: variable 'parsed' must be named 'out'
  auto parsed = parse(input);
}
void selections()
{
  produce(1);
  produce(1.0);
}
