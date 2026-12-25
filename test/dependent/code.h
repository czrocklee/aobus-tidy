// SPDX-License-Identifier: MIT
// Copyright (c) 2024-2026 Aobus Contributors
//
// Code that depends on template parameters, which nothing instantiates. Clang does not know its types and functions, so
// a check that expects them crashes. The test runs all checks and ignores what they report.
#pragma once
#include "complete.h"
#include <algorithm>
#include <array>
#include <coroutine>
#include <cstring>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <typeinfo>
#include <utility>
#include <variant>
#include <vector>

// The advice to declare this class forward needs a comparison of the whole file with a variant.
struct Client
{
  Complete* object;
};

// clang-format off
template<class T, class U, int N, template<class> class TT, class... Ts>
void statements(T t, U u, T* p, Ts... ts)
{
  { delete t; }
  { delete p; }
  { delete[] t; }
  { ::delete t; }
  { (void)typeid(int T::*); }
  { (void)typeid(T); }
  { (void)typeid(t); }
  { (void)typeid(T*); }
  { (void)typeid(typename T::type); }
  { (void)typeid(int T::* const&); }
  { (void)typeid(void (T::*)()); }
  { T a(t); }
  { T a{t}; }
  { T a = t; }
  { T a; }
  { T a(t, u); }
  { T a{t, u}; }
  { T a = {t, u}; }
  { T a(); }
  { T a = T(); }
  { T a = T{}; }
  { T a = T(t); }
  { T a = T{t}; }
  { T a = T(t, u); }
  { auto a = T(t); }
  { auto a = T{t}; }
  { auto a{t}; }
  { auto a(t); }
  { auto a = t; }
  { auto* a = p; }
  { auto& a = t; }
  { auto&& a = t; }
  { decltype(auto) a = (t); }
  { std::thread a(t); }
  { std::thread a{t}; }
  { std::thread a = std::thread(t); }
  { std::thread a = std::thread{t, u}; }
  { auto a = std::thread(t); }
  { std::thread a(t, u); }
  { std::thread a([](T) {}, t); }
  { std::thread a([](auto) {}, t); }
  { std::thread a(ts...); }
  { std::thread a{ts...}; }
  { std::thread a(std::ref(t)); }
  { std::thread a(std::bind(t)); }
  { std::thread a(std::bind(t, u)); }
  { std::thread a(&T::run, p); }
  { std::thread a(&T::run, &t); }
  { std::thread a([&] { t(); }); }
  { std::thread a; a = std::thread(t); }
  { std::thread a; t = std::move(a); }
  { std::thread a; t(std::move(a)); }
  { std::thread a; t.push_back(std::move(a)); }
  { std::thread a; std::swap(a, t); }
  { std::vector<std::thread> a; a.emplace_back(t); }
  { std::vector<std::thread> a(t); }
  { std::vector<std::thread> a{t}; }
  { std::vector<std::thread> a; a.push_back(t); }
  { std::vector<std::thread> a; for (auto& x : a) t(x); }
  { std::array<std::thread, N> a; a[N] = std::thread(t); }
  { std::array<std::thread, 2> a{std::thread(t)}; }
  { std::pair<std::thread, T> a(t, u); }
  { std::pair<std::thread, T> a{t, u}; }
  { std::tuple<std::thread, T> a{t, u}; }
  { std::optional<std::thread> a(t); }
  { std::optional<std::thread> a; a.emplace(t); }
  { std::thread a[N]; a[0] = std::thread(t); }
  { std::thread a[2] = {std::thread(t), std::thread(u)}; }
  { T a = std::thread(t); }
  { std::thread a(T{}); }
  { std::thread a(T::run); }
  { std::thread a(T::template run<U>); }
  { std::thread a{T::run, t.x}; }
  { std::thread a((t)); }
  { std::thread a(N ? t : u); }
  { std::thread a(+t); }
  { std::thread a(t + u); }
  { std::thread a(t->x); }
  { std::thread a(t[0]); }
  { std::thread a(t()); }
  { std::thread a(p->*u); }
  { std::thread a(static_cast<T&&>(t)); }
  { std::thread a(std::forward<T>(t)); }
  { std::thread a = t; }
  { std::thread a = t(); }
  { std::thread a = {t}; }
  { std::thread& a = t; }
  { std::thread* a = t; }
  { std::thread* a = new std::thread(t); }
  { std::thread* a = new std::thread{t}; delete a; }
  { auto a = std::make_unique<std::thread>(t); }
  { std::unique_ptr<std::thread> a(t); }
  { std::jthread a(t); }
  { static std::thread a(t); }
  { thread_local std::thread a(t); }
  { std::map<T, std::thread> a; a[t] = std::thread(u); }
  { std::map<T, std::thread> a{{t, std::thread(u)}}; }
  { std::variant<std::thread, T> a(t); }
  { auto [x, y] = std::pair<std::thread, T>(t, u); }
  { auto [x, y] = t; std::thread a(x); }
  { std::thread a([t] {}); }
  { std::thread a([x = t] {}); }
  { std::thread a([...x = ts] {}); }
  { std::thread a([&, p] { p->run(t); }, ts...); }
  { (void)std::thread(t).get_id(); }
  { std::thread(t).join(); }
  { std::thread a{std::bind_front(t, u)}; }
  { std::thread a(std::mem_fn(&T::run), t); }
  { std::async(t); }
  { std::packaged_task<void()> a(t); std::thread b(std::move(a)); }
  { return void(std::thread(t)); }
  { std::unique_lock a(t); }
  { std::unique_lock<T> a(t); }
  { std::unique_lock<T> a{t}; }
  { std::unique_lock<T> a(t, u); }
  { std::unique_lock<T> a = std::unique_lock<T>(t); }
  { std::unique_lock<std::mutex> a(t); }
  { std::unique_lock<typename T::mutex> a(t.m); }
  { std::lock_guard a(t); }
  { std::scoped_lock a(ts...); }
  { volatile T a = t; }
  { volatile T a(t); }
  { volatile T* a = p; }
  { extern volatile T a; }
  { if (t) {} }
  { if (t == nullptr) {} }
  { if (!p) {} }
  { if (t.find(u) != t.end()) {} }
  { if (std::find(t.begin(), t.end(), u) != t.end()) {} }
  { if (std::ranges::find(t, u) != t.end()) {} }
  { if (std::ranges::find(t, u) == std::end(t)) {} }
  { if (std::ranges::count(t, u) > 0) {} }
  { if (std::ranges::count(t, u) == 0) {} }
  { if (std::ranges::find_if(t, u) != t.end()) {} }
  { if (std::ranges::find_if(t, [&](auto const& x) { return x.a == u; }) != t.end()) {} }
  { if (std::ranges::find_if(t, [&](T const& x) { return x == u; }) == t.end()) {} }
  { auto a = std::ranges::find(t, u); if (a != t.end()) {} }
  { auto a = t.find(u); if (a != t.end()) { a->second; } }
  { std::ranges::sort(t, [](auto const& x, auto const& y) { return x.a < y.a; }); }
  { std::ranges::sort(t, [](T const& x, T const& y) { return x.a < y.a; }); }
  { std::ranges::sort(t, [](T const& x, T const& y) { return x.a() < y.a(); }); }
  { std::sort(t.begin(), t.end(), [](T const& x, T const& y) { return x.a < y.a; }); }
  { std::min_element(t.begin(), t.end()); }
  { (void)*std::ranges::min_element(t); }
  { (void)*std::min_element(t.begin(), t.end(), u); }
  { (void)*std::ranges::max_element(t, {}, u); }
  { t.erase(std::remove(t.begin(), t.end(), u), t.end()); }
  { t.erase(std::remove_if(t.begin(), t.end(), u), t.end()); }
  { std::erase_if(t, u); }
  { t.substr(0, 3) == "abc"; }
  { if (t.substr(0, N) == u) {} }
  { if (t.find("x") == 0) {} }
  { if (t.compare(0, 3, "abc") == 0) {} }
  { std::string s; if (s.find(t) == 0) {} }
  { std::string s; if (s.substr(0, t.size()) == t) {} }
  { std::string s; if (s.find(u) == std::string::npos) {} }
  { std::string s(t); }
  { std::string s{t}; }
  { std::string s = t; }
  { std::string s("abc", N); }
  { std::string_view s(t); }
  { std::string s = std::string(t) + u; }
  { std::array<T, N> a; }
  { std::array<T, N> a{}; }
  { std::array<T, 2> a{t, t}; }
  { std::array<T, 2> a = {t, t}; }
  { std::array<T, 2> a{{t, t}}; }
  { std::array<int, N> a{1, 2}; }
  { std::array<T, sizeof...(ts)> a{ts...}; }
  { auto a = std::array<T, 2>{t, t}; }
  { std::array<TT<T>, 1> a{TT<T>{}}; }
  { std::array a{t, t}; }
  { T a[2] = {t, t}; }
  { T a[N]{}; }
  { int a[sizeof(T)]; }
  { std::vector<T> a(N, t); }
  { std::vector<T> a{t, t}; }
  { std::vector<T> a = std::vector<T>(N); }
  { std::vector<T> a = std::vector<T>{t}; }
  { std::vector<T> a(t.begin(), t.end()); }
  { auto a = std::vector<T>(t); }
  { std::pair<T, U> a(t, u); }
  { std::pair<T, U> a = std::pair<T, U>(t, u); }
  { auto a = std::pair<T, U>{t, u}; }
  { std::pair a(t, u); }
  { std::optional<T> a = std::optional<T>(t); }
  { std::optional<T> a = std::nullopt; }
  { std::optional<T> a{std::in_place, t, u}; }
  { std::unique_ptr<T> a(new T(t)); }
  { std::unique_ptr<T> a{new T}; }
  { auto a = std::make_unique<T>(t); }
  { std::shared_ptr<T> a = std::make_shared<T>(ts...); }
  { std::function<void(T)> a = t; }
  { std::function<T(U)> a([](U x) { return T(x); }); }
  { TT<T> a; }
  { TT<T> a{t}; }
  { TT<T> a(t); }
  { TT<T> TT2 = TT<T>{t}; }
  { TT a{t}; }
  { auto a = TT{t}; }
  { auto a = TT<T>(t); }
  { typename T::type a; }
  { typename T::type a(t); }
  { typename T::type a{t}; }
  { typename T::type a = typename T::type(t); }
  { typename T::template X<U> a(t); }
  { auto a = typename T::type{t}; }
  { auto a = [](T x) { return x; }; }
  { auto a = [](auto x) { return x; }; }
  { auto a = []<class V>(V x) -> T { return T(x); }; }
  { auto a = [&](T x) -> bool { return x == u; }; a(t); }
  { [](T, U) {}(t, u); }
  { [](U a = U()) { (void)a; }(); }
  { int x = t; }
  { int x(t); }
  { int x{t}; }
  { long x = t.size(); }
  { unsigned long x = sizeof(T); }
  { long long x = N; }
  { bool x = t; }
  { bool x = p; }
  { bool x(p); }
  { bool x{p != nullptr}; }
  { bool x = static_cast<bool>(t); }
  { bool x = bool(t); }
  { bool x = !t; }
  { bool x = t && u; }
  { float x = t; }
  { char x = t; }
  { short x = static_cast<short>(t); }
  { auto x = static_cast<int>(t); }
  { auto x = (int)t; }
  { auto x = int(t); }
  { auto x = int{t}; }
  { auto x = dynamic_cast<U*>(p); }
  { auto x = reinterpret_cast<U*>(p); }
  { auto x = const_cast<T*>(p); }
  { auto x = (U)t; }
  { int x = {}; }
  { int* x = t; }
  { T::type * p; }
  { (void)t; }
  { (void)t(); }
  { (void)u.x; }
  { (void)new T; }
  { (void)new T(t); }
  { (void)new T{t}; }
  { (void)new T[N]; }
  { (void)new T[N]{t}; }
  { (void)new (p) T(t); }
  { (void)new (p) T{t, u}; }
  { (void)new auto(t); }
  { (void)new TT(t); }
  { (void)T(); }
  { (void)T{}; }
  { (void)T(t, u); }
  { (void)T{t, u}; }
  { (void)typename T::type(); }
  { (void)typename T::type{t}; }
  { std::ignore = t; }
  { std::ignore = t(); }
  { t; }
  { t(); }
  { t.x; }
  { t->x; }
  { t.x(); }
  { t.template x<U>(); }
  { t.~T(); }
  { p->~T(); }
  { t.operator()(u); }
  { T::x; }
  { T::x(t); }
  { T::template x<U>(t); }
  { t.U::x; }
  { t = u; }
  { t += u; }
  { t = {u}; }
  { t = {u, u}; }
  { t++; }
  { ++t; }
  { *t; }
  { &t; }
  { -t; }
  { t[u]; }
  { t[N]; }
  { t(ts...); }
  { t.*u; }
  { t->*u; }
  { (t.*u)(); }
  { t, u; }
  { t ? t : u; }
  { t ?: u; }
  { t <=> u; }
  { t == u; }
  { t < u; }
  { t << u; }
  { co_f(ts...); }
  { (ts, ...); }
  { (... + ts); }
  { (ts + ... + 0); }
  { (t(ts), ...); }
  { sizeof...(ts); }
  { sizeof(t); }
  { alignof(T); }
  { noexcept(t()); }
  { offsetof(T, x); }
  { __builtin_offsetof(T, x[N]); }
  { requires { t.x; }; }
  { requires { typename T::type; { t.x } -> std::same_as<U>; requires N > 1; }; }
  { std::same_as<T, U>; }
  { __is_same(T, U); }
  { __is_trivially_constructible(T, U, Ts...); }
  { std::is_same_v<T, U>; }
  { T::value; }
  { &T::x; }
  { &T::run; }
  { nullptr == t; }
  { throw t; }
  { throw T(t); }
  { __func__; }
  { this_thread_f(t); }
  { std::move(t); }
  { std::forward<T>(t); }
  { std::swap(t, u); }
  { std::get<N>(t); }
  { std::get<T>(t); }
  { get<N>(t); }
  { begin(t); }
  { std::begin(t); }
  { std::bind(t, std::placeholders::_1); }
  { std::invoke(t, u); }
  { std::strlen(t); }
  { strlen(t); }
  { ::strlen(t); }
  { memcpy(p, t, N); }
  { std::memcpy(p, &t, sizeof(T)); }
  { printf("%d", t); }
  { for (auto x : t) {} }
  { for (auto& x : t) { u(x); } }
  { for (T x : t) {} }
  { for (auto [a, b] : t) {} }
  { for (auto const& [a, b] : t.items()) { u(a, b); } }
  { for (int i = 0; i < t.size(); ++i) {} }
  { for (auto i = t.begin(); i != t.end(); ++i) {} }
  { for (auto const& x : t) if (x == u) return; }
  { for (std::thread a(t); u;) {} }
  { while (auto x = t()) {} }
  { while (T x = t) { break; } }
  { do { t(); } while (u); }
  { switch (t) { case N: break; default:; } }
  { switch (T x = t) { case T::a: break; case U::b: return; } }
  { if (T x = t) {} }
  { if (auto x = t; x) {} }
  { auto x = t; if (x) {} }
  { auto x = t(); if (x == u) { x.y; } }
  { T x(t); if (x) {} }
  { T x{t}; switch (x) { default:; } }
  { auto [x, y] = t; if (x) {} }
  { if constexpr (N > 1) { t(); } else { u(); } }
  { if constexpr (std::is_same_v<T, U>) {} }
  { if constexpr (requires { t.x; }) { t.x; } }
  { if consteval { t(); } }
  { try { t(); } catch (T const& e) { throw; } catch (...) {} }
  { try { t(); } catch (T) {} }
  { goto end; end: t(); }
  { static T x; }
  { static T x(t); }
  { static_assert(sizeof(T) > 0); }
  { static_assert(N > 0, "x"); }
  { using V = typename T::type; V x; }
  { using V = T; V x(t); }
  { using namespace std; }
  { using std::swap; swap(t, u); }
  { struct L { T a; U b = U(); }; L l{t, u}; }
  { struct L { T a; }; L l(t); }
  { struct L { T* a; explicit L(T* x) : a(x) {} }; L l(p); }
  { struct L : T { using T::T; }; L l(t); }
  { struct L { int b : N; }; }
  { union L { T a; U b; }; L l{t}; }
  { enum E { A = N, B = sizeof(T) }; E e = A; }
  { enum class E : typename T::type { A }; }
  { auto e = T::E::a; }
  { asm(""); }
  { return; }
  { { t(); } }
  { ; }
  { T const& r = t; }
  { T& r = t; }
  { T&& r = T(); }
  { T const& r{T()}; }
  { std::reference_wrapper<T> r(t); }
  { std::filesystem::path q(t); }
  { std::filesystem::path q = t; }
  { std::filesystem::path q = std::string(t); }
  { std::filesystem::path q; q = t; q /= u; q.string() == t; }
  { std::string q = std::filesystem::path(t).string(); }
  { T bResult = t; }
  { T* ptr = p; }
  { T* optValue = p; }
  { std::optional<T> value = t; if (value) { *value; } }
  { std::optional<T> optValue(t); if (optValue.has_value()) { optValue.value(); } }
  { std::unique_ptr<T> ptr; }
  { auto result = t.run(); if (!result) { return; } }
  { auto x = std::unique_ptr<T>(p); if (x) {} }
  { decltype(t) x; }
  { decltype(t.x) x = t.x; }
  { decltype(auto) x = t.x; }
  { std::remove_cvref_t<T> x(t); }
  { std::remove_cvref_t<T> x = std::remove_cvref_t<T>{t}; }
  { std::conditional_t<(N > 1), T, U> x{t}; }
  { __typeof__(t) x = t; }
  { _Complex float x = t; }
  { T x [[maybe_unused]] = t; }
  { [[maybe_unused]] auto x = T(t); }
  { alignas(T) char x[sizeof(T)]; }
  { alignas(N) T x; }
  { constexpr T x = N; }
  { constexpr T x{N}; }
  { constinit static T x = N; }
  { auto x = {t, t}; }
  { auto x = std::initializer_list<T>{t, t}; }
  { T x = {.a = t, .b = u}; }
  { T x{.a = t}; }
  { T x({t, u}); }
  { T x((t)); }
  { T x(U(t)); }
  { T x(U(t), U{u}); }
  { T x(ts...); }
  { T x{ts...}; }
  { T x{ts..., t}; }
  { T x = T(ts...); }
  { T x = T{ts...}; }
  { auto x = T(ts...); }
  { T x(std::move(t)); }
  { T x = std::move(t); }
  { T x = [&] { return t; }(); }
  { T x = N; }
  { T x(N); }
  { T x(nullptr); }
  { T x = nullptr; }
  { T x("a"); }
  { T x = "a"; }
  { T x{0}; }
  { T x = 0; }
  { T x(1.5); }
  { T const x(t); }
  { T const* const x = p; }
  { T (*x)(U) = t; }
  { T (*x)(U)(t); }
  { T U::* x = t; }
  { T U::* x(t); }
  { T U::* x = &U::a; }
  { void (T::*x)() = &T::run; }
  { T (&x)[N] = t; }
  { int (*x)[N] = t; }
  { T x, y; }
  { T x(t), y(u); }
  { T x = t, *y = p; }
  { T T2 = T(t); }
  { T T2(t); }
  { T t2 = T{t2}; }
}

namespace declarations0
{
  template <class T> struct A { T a; A(T x) : a(x) {} ~A() { delete a; } };
}
namespace declarations1
{
  template <class T> struct A { T a = T(); T b{}; T* c = nullptr; };
}
namespace declarations2
{
  template <class T> struct A : T { using T::T; using T::x; A() : T() {} };
}
namespace declarations3
{
  template <class T> struct A : T { A(int x) : T(x), b{x} {} T b; };
}
namespace declarations4
{
  template <class... T> struct A : T... { using T::operator()...; A(T... x) : T(x)... {} }; template <class... T> A(T...) -> A<T...>;
}
namespace declarations5
{
  template <class T> struct A { std::thread t; A(T x) : t(x) {} };
}
namespace declarations6
{
  template <class T> struct A { std::thread t{T()}; };
}
namespace declarations7
{
  template <class T> struct A { std::unique_ptr<T> p; std::unique_ptr<typename T::type> q; std::vector<std::unique_ptr<T>> r; };
}
namespace declarations8
{
  template <class T> struct A { ~A(); T* p; }; template <class T> A<T>::~A() { delete p; }
}
namespace declarations9
{
  template <class T> struct A { A(A const&) = delete; T t; ~A() { t.close(); } };
}
namespace declarations10
{
  template <class T> struct A { virtual ~A() = default; virtual void f(T) = 0; }; template <class T> struct B : A<T> { void f(T) override {} };
}
namespace declarations11
{
  template <class T> struct A final { virtual void f(); };
}
namespace declarations12
{
  template <class T> struct A { virtual void f(); }; struct B : A<int> { void f() override; };
}
namespace declarations13
{
  template <class T> struct A { operator T() const; explicit operator bool() const; T operator()(T) const; bool operator==(A const&) const = default; auto operator<=>(A const&) const = default; };
}
namespace declarations14
{
  template <class T> struct A { T operator[](int); T operator*(); T* operator->(); };
}
namespace declarations15
{
  template <class T> struct A { static T s; static constexpr T c = T(); static inline T i{}; }; template <class T> T A<T>::s = T(1);
}
namespace declarations16
{
  template <class T> struct A { enum E { X = sizeof(T) }; E e; };
}
namespace declarations17
{
  template <class T> struct A { union { T a; int b; }; };
}
namespace declarations18
{
  template <class T> struct A { struct B { T x; }; B b; typename A<T*>::B c; };
}
namespace declarations19
{
  template <class T> struct A { friend void swap(A&, A&) {} template <class U> friend struct A; friend T; };
}
namespace declarations20
{
  template <class T> struct A { template <class U> A(U x) : t(x) {} template <class U> void f(U); T t; }; template <class T> template <class U> void A<T>::f(U u) { t = u; }
}
namespace declarations21
{
  template <class T> [[nodiscard]] T f(T t) { return T(t); }
}
namespace declarations22
{
  template <class T> [[nodiscard]] auto f(T t) -> decltype(t.x()) { return t.x(); }
}
namespace declarations23
{
  template <class T> auto f(T t) { return t; }
}
namespace declarations24
{
  template <class T> auto f(T t) -> T { return {t}; }
}
namespace declarations25
{
  template <class T> auto f(T t) -> typename T::type { return {}; }
}
namespace declarations26
{
  template <class T> decltype(auto) f(T&& t) { return std::forward<T>(t); }
}
namespace declarations27
{
  template <class T> bool f(T t) { return t; }
}
namespace declarations28
{
  template <class T> bool f(T* t) { return t; }
}
namespace declarations29
{
  template <class T> bool f(T t) { return t.a && t.b(); }
}
namespace declarations30
{
  template <class T> T f(T t) requires (sizeof(T) > 1) { return t; }
}
namespace declarations31
{
  template <class T> requires requires(T t) { t.x; } void f(T t) { t.x; }
}
namespace declarations32
{
  template <class T> concept C = requires(T t) { { t.x } -> std::convertible_to<int>; typename T::type; }; template <C T> void f(T); void g(C auto x) { delete x; }
}
namespace declarations33
{
  template <class T> void f(T t = T()) {}
}
namespace declarations34
{
  template <class T> void f(T t = {}, T* = nullptr) {}
}
namespace declarations35
{
  template <class T> void f(T (&a)[3]) {}
}
namespace declarations36
{
  template <class T, int N> void f(T (&a)[N]) { for (auto& x : a) x = T(); }
}
namespace declarations37
{
  template <class T> void f(std::vector<T> const& v) { v.size(); }
}
namespace declarations38
{
  template <class T> void f(std::optional<T> v) { if (v) *v; }
}
namespace declarations39
{
  template <class T> void f(std::thread t, T u) { u(std::move(t)); }
}
namespace declarations40
{
  template <class T> void f(std::vector<std::thread>& v, T u) { v.emplace_back(u); v.push_back(std::thread(u)); }
}
namespace declarations41
{
  template <class T> std::thread f(T t) { return std::thread(t); }
}
namespace declarations42
{
  template <class T> std::thread f(T t) { std::thread a(t); return a; }
}
namespace declarations43
{
  template <class T> int v = T();
}
namespace declarations44
{
  template <class T> T v = T(1);
}
namespace declarations45
{
  template <class T> constexpr T v{1};
}
namespace declarations46
{
  template <class T> std::thread v(T{});
}
namespace declarations47
{
  template <class T> using V = typename T::type; template <class T> void f(V<T> x) { V<T> y(x); }
}
namespace declarations48
{
  template <class T> int f(T t) try { return t; } catch (...) { return 0; }
}
namespace declarations49
{
  template <class T> void f(T t) noexcept(noexcept(t())) { t(); }
}
namespace declarations50
{
  template <class T> struct A { explicit(sizeof(T) > 1) A(T); };
}
namespace declarations51
{
  template <class T> struct A { int b : sizeof(T); alignas(T) char c; };
}
namespace declarations52
{
  template <class T> struct A { T a[2]; int b[sizeof(T)]; T c[]; };
}
namespace declarations53
{
  template <class T> struct S { T t; }; template <class T> S(T) -> S<T>; template <class T> void f(T t) { S s{t}; S<T> r{t}; S<T> q = S<T>{t}; }
}
namespace declarations54
{
  template <class T> struct Task { struct promise_type { T get_return_object(); std::suspend_never initial_suspend(); std::suspend_never final_suspend() noexcept; void return_void(); void unhandled_exception(); }; }; template <class T> Task<T> f(T t) { co_await t; co_return; }
}
namespace declarations55
{
  template <class T> auto f(T t) { co_await t; }
}
namespace declarations56
{
  template <class T> auto f(T t) { co_return t; }
}
namespace declarations57
{
  template <class T> void f(auto a, T b, auto... c) { (c(a), ...); b(a); }
}
namespace declarations58
{
  template <auto V> int f() { return V; } template <auto V> struct A { decltype(V) v = V; };
}
namespace declarations59
{
  template <template <class> class TT, class T> TT<T> f(TT<T> t) { return TT<T>(t); }
}
namespace declarations60
{
  template <class T> void f(T t) { [&](auto x) { delete x; std::thread a(x); T b(x); }(t); }
}
namespace declarations61
{
  template <class T> void f(T t) { struct L { T a; void g() { delete a; std::thread b(a); } }; }
}
namespace declarations62
{
  template <class T> extern int const e;
}
namespace declarations63
{
  template <class T> struct A { void f(this auto&& self) { self.g(); } void g(); };
}
namespace declarations64
{
  template <class T> void f(T t) { T::template g<int>(t); t.template h<T>(); }
}
namespace declarations65
{
  template <class T> void f(T t) { if (auto x = t.f(); x && x->g) { delete x; } }
}
namespace declarations66
{
  void f(auto t) { delete t; }
}
namespace declarations67
{
  struct A { template <class T> A(T t) { delete t; } };
}
namespace declarations68
{
  struct A { template <class T> void f(T t) { std::thread(t).detach(); a = std::thread(t); } std::thread a; };
}
namespace declarations69
{
  template <class T> struct A; template <class T> struct A<T*> { T* p; ~A() { delete p; } };
}
namespace declarations70
{
  template <class T> struct A { std::thread a; void f(T t) { a = std::thread(t); a = t; std::swap(a, t.a); } };
}
namespace declarations71
{
  template <class T, class = std::enable_if_t<sizeof(T) == 1>> void f(T t) { t(); }
}
namespace declarations72
{
  template <class T> struct A { T& r; A(T& t) : r(t) {} A& operator=(A const&) = delete; };
}
namespace declarations73
{
  template <class T> struct A { std::lock_guard<T> l; A(T& m) : l(m) {} };
}
// clang-format on
