# SPDX-License-Identifier: MIT

"""Headers that use a class X from a header of its own.

With the suggested declaration in place of that header, they must still compile.
"""

import re

from harness import Batch, Source

PRELUDE = """
#pragma once
#include <algorithm>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <tuple>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>
namespace lib {
template<class T> struct Box { T* p; T& get() const; };
template<class T> struct Own { T* p = nullptr; ~Own() { delete p; static_assert(sizeof(T) > 0); } };
template<class T> struct Store { alignas(T) unsigned char bytes[sizeof(T)]; };
template<class T> struct Nested { typename T::value_type* v; };
template<class T> struct Deep { Box<T> b; Store<T>* s; };
template<class T> struct Deeper { Store<T> s; };
template<class T, int N> struct Ring { T* items[N]; };
template<class T, class = void> struct Pick { T* p; };
template<class T> struct Pick<T, std::void_t<typename T::value_type>> { int i; };
template<class T> using Pair = Ring<T, 2>;
template<class T> using Bytes = Ring<char, sizeof(T)>;
template<class T> using Value = typename T::value_type;
template<class T> struct ByValue { T value; };
template<class T> struct Lazy { using type = T; T* p; static T make(); void set(T const&); };
template<class T> void opaque(T*);
template<class T> void opaqueRef(T const&);
template<class T> void sized(T*, unsigned = sizeof(T));
template<class T> void quiet(T*) noexcept(sizeof(T) < 64);
template<class T> auto field(T* p) -> decltype(p->value);
long field(...);
template<class T> int body(T* p) { return p != nullptr; }
template<class T> int look(T* p) { return sizeof(*p); }
int pick(void const*);
template<class T, class = std::enable_if_t<std::is_empty_v<T>>> char pick(T*);
int plain(void const*);
struct Sink { Sink(void const*); };
struct Any { template<class T> Any(T const&); };
void take(Any const&);
struct Greedy { Greedy(void const*); template<class T> requires (sizeof(T) < 2) Greedy(T*); };
}
"""


def table(text: str) -> list[str]:
    return text.strip().splitlines()


# What the header of X can contain, besides X and a base class.
MEMBERS = table("""
int value;
using value_type = int;
static constexpr int count = 2;
~X();
virtual void run();
bool operator==(X const&) const;
operator int() const;
X(int);
X() = default;
static X* make();
void* operator new(decltype(sizeof(0)));
""")
NEIGHBORS = table("""
struct Y;
struct Y { };
enum class E { A };
using Alias = int;
void helper(X*);
template<class T> struct Tmpl { T* t; };
inline int global = 0;
""")

# In the tables below, $p stands for a pointer to X, $r for an X and @ for a name.
FIELDS = table("""
X* @{};
X const* @;
X& @;
X* @[2];
X* (*@)(X&);
void (X::*@)();
static X* @;
static X @;
inline static X* @ = nullptr;
mutable X const* @;
alignas(X) char @[8];
char @[sizeof(X*)];
std::unique_ptr<X> @;
std::unique_ptr<X[]> @;
std::unique_ptr<X, void (*)(X*)> @;
std::unique_ptr<lib::Box<X>> @;
std::unique_ptr<lib::ByValue<X>> @;
std::shared_ptr<X> @;
std::vector<X*> @;
std::vector<X> @;
std::vector<std::unique_ptr<X>> @;
std::map<int, X*> @;
std::map<X*, int> @;
std::function<X(X&)> @;
std::optional<X*> @;
std::atomic<X*> @;
std::tuple<X*, int> @;
std::span<X*> @;
std::reference_wrapper<X> @;
std::conditional_t<std::is_empty_v<X>, int, X*> @;
std::remove_const_t<X>* @;
lib::Box<X> @;
lib::Own<X> @;
lib::Store<X> @;
lib::Store<X*> @;
lib::Store<X>* @;
lib::Nested<X> @;
lib::Deep<X> @;
lib::Deeper<X> @;
lib::Ring<X, 3> @;
lib::Pick<X> @;
lib::Pair<X> @;
lib::Bytes<X> @;
lib::Value<X> @;
lib::ByValue<X> @;
lib::ByValue<X*> @;
lib::ByValue<X>* @;
lib::Lazy<X> @;
Y* @;
Tmpl<int> @;
Alias @;
E @;
X* @ = nullptr; int g = global;
""")
FRIENDS = table("""
friend struct X;
friend X;
""")
DECLARATIONS = table("""
X* make();
X build();
struct X* c();
Y* other();
extern X instance;
inline X* instance = nullptr;
void run(X& r);
void run(X r);
void run(X const& r = {});
void run(X* r = nullptr);
void run(std::vector<X> const& v);
void run(std::vector<X*> v);
void sink(std::unique_ptr<X> x) { }
void sink(std::unique_ptr<X>& x) { }
void sink(std::shared_ptr<X> x) { }
std::unique_ptr<X> make();
std::unique_ptr<X> make() { return nullptr; }
X operator+(X const&, X const&);
template<class T> void run(T t, X* p) { (void)(t == p); }
template<class T> T run(X* p) { return p; }
template<class T> void run(X* p) { T t(p); }
template<class T> void run(X* p) { T t = p; }
template<class T> void run(X* p, T t) { t.call(p); }
template<class T> void run(X* p, T t) { call(p, t); }
template<class T> void run(X& r, T t) { t = r; }
template<class T> void run(X* p, T t) { p->go(t); }
template<class T> void run(X* p, T t) { (void)p[t]; }
template<class T> struct S { T* t; X* x; };
struct D : X { };
struct D : lib::Box<X> { };
struct D : lib::Store<X> { };
using X_ = X;
using lib::Box; Box<X>* b();
static_assert(sizeof(X*) == 8);
static_assert(sizeof(X) < 64);
static_assert(!std::is_same_v<X, int>);
static_assert(std::is_class_v<X>);
concept C = requires(X& x) { x; };
""")
SPECIAL_MEMBERS = table("""
Holder();
~Holder();
Holder(); ~Holder();
Holder() { }
~Holder() { }
Holder() = default;
~Holder() = default;
Holder(Holder&&) = default;
""")

# The parameters that the bodies of functions can use.
PARAMETERS = {
    "p": "X* p",
    "q": "X* q",
    "r": "X& r",
    "cr": "X const& cr",
    "pp": "X** pp",
    "arr": "X* (&arr)[2]",
    "v": "void* v",
    "c": "bool c",
    "u": "std::unique_ptr<X>& u",
    "s": "std::shared_ptr<X>& s",
    "w": "std::weak_ptr<X>& w",
    "vec": "std::vector<X*>& vec",
    "map": "std::map<int, X*>& map",
    "atom": "std::atomic<X*>& atom",
    "tup": "std::tuple<X*>& tup",
    "opt": "std::optional<X*>& opt",
    "rw": "std::reference_wrapper<X>& rw",
    "box": "lib::Box<X>& box",
    "ring": "lib::Ring<X, 2>& ring",
    "owner": "std::unique_ptr<X>* owner",
    "holder": "Holder* holder",
}
NAMES = {
    "p": table("""
p
q
&r
arr[1]
box.p
u.get()
s.get()
vec[0]
vec.back()
*pp
*opt
w.lock().get()
nullptr
"""),
    "r": table("""
r
cr
*p
*u
*s
box.get()
"""),
}
EXPRESSIONS = {
    "p": table("""
(c ? $p : $p)
(p ?: q)
(v, $p)
($p + 1)
p++
new X
&$r
(X*)v
static_cast<X*>(v)
reinterpret_cast<X*>(v)
const_cast<X*>($p)
dynamic_cast<X*>($p)
static_cast<X*>(static_cast<void*>($p))
__builtin_launder($p)
[&] { return $p; }()
std::addressof($r)
std::exchange(p, $p)
std::get<0>(tup)
*std::find(vec.begin(), vec.end(), p)
atom.load()
ring.items[1]
map.at(1)
"""),
    "r": table("""
(*$p)
$p[0]
(c ? $r : $r)
(X&)r
X{}
static_cast<X const&>($r)
std::move($r)
std::as_const(r)
std::forward<X&>(r)
rw.get()
"""),
}
STATEMENTS = table("""
(void)$p;
(void)$r;
(void)($p == $p);
(void)($p != nullptr);
(void)($p < $p);
(void)($p - $p);
(void)($r == $r);
(void)($r, 1);
(void)sizeof($p);
(void)sizeof($r);
(void)typeid($p);
(void)typeid($r);
(void)noexcept($r);
(void)requires { $r; };
(void)static_cast<bool>($p);
(void)reinterpret_cast<long>($p);
(void)dynamic_cast<void*>($p);
(void)__builtin_addressof(r);
void const* z = $p;
bool z = $p;
int z = $r;
auto z = $p; (void)z;
auto& z = $r; (void)z;
auto z = $r;
decltype($p) z{};
X const& z = $r; (void)&z;
X* z[2] = {$p, $p};
static X* z = nullptr;
int X::* z = nullptr; (void)z;
extern X table[]; (void)&table;
struct L { X* m; ~L() { } }; L z{};
if ($p) { }
if (auto* z = $p; z && !$p) { }
switch (0) { case 0: (void)$p; }
for (auto* z : vec) { (void)z; }
for (auto& z : arr) { z = nullptr; }
throw $p;
throw $r;
delete $p;
delete owner;
delete holder;
*holder = {};
[](auto* z) { (void)z; }($p);
[](auto& z) { (void)sizeof(z); }($r);
[](X* z) { (void)z; }($p);
lib::opaque($p);
lib::opaqueRef($r);
lib::sized($p);
lib::quiet($p);
lib::body($p);
lib::look($p);
lib::plain($p);
lib::take($p);
lib::take($r);
lib::Sink z{$p};
lib::Greedy z{$p};
lib::Any z = $p;
lib::Box<X> z{};
lib::Own<X> z;
(void)lib::field($p);
static_assert(std::is_same_v<decltype(lib::field($p)), int>);
static_assert(sizeof(lib::pick($p)) == 1);
static_assert(sizeof(lib::pick($p)) == 4);
u = nullptr;
u.reset();
(void)(u == nullptr);
std::unique_ptr<X> z{$p};
std::unique_ptr<X> z = std::move(u);
std::unique_ptr<Holder> z{holder};
s.reset();
s.reset($p);
(void)(s == s);
(void)(s == std::shared_ptr<X const>{});
std::shared_ptr<X> z = s;
std::weak_ptr<X> z = s;
vec.push_back($p);
vec.emplace_back($p);
vec.clear();
std::vector<X*> z(vec.rbegin(), vec.rend());
(void)std::ranges::find(vec, q);
++atom;
atom.store(nullptr);
atom.fetch_add(1);
std::swap(p, q);
std::swap(arr[0], q);
std::destroy_at(holder);
(void)std::hash<X*>{}($p);
(void)std::span<X*>{arr};
std::pair<X*, int> z{$p, 1};
std::pair z{$p, 1};
std::optional<X*> z = $p;
std::function<void(X&)> z;
std::function<void(X&)> z; z($r);
""")


class ForwardBatch(Batch):
    alias = "aobus-strict-forward-declaration"
    suffix = ".h"
    count = 150

    def expand(self, text: str, depth: int = 0) -> str:
        def replacement(match: re.Match[str]) -> str:
            choices = NAMES[match[1]]
            if depth < 2:
                choices = choices * 2 + EXPRESSIONS[match[1]]
            return self.expand(self.rng.choice(choices), depth + 1)

        return re.sub(r"\$([pr])", replacement, text)

    def provider(self) -> str:
        def some(choices: list[str], probability: float) -> str:
            return " ".join(x for x in choices if self.rng.random() < probability)

        has_base = self.rng.random() < 0.35
        base = "struct B { virtual ~B(); }; " if has_base else ""
        bases = " : B" if has_base else ""
        members = some(MEMBERS, 0.35)
        return f"{base}struct X{bases} {{ {members} }}; {some(NEIGHBORS, 0.18)}"

    def function(self, index: int) -> str:
        body = self.expand(self.rng.choice(STATEMENTS))
        # Only the parameters in use, because each can need the definition of X.
        parameters = ", ".join(
            declaration
            for name, declaration in PARAMETERS.items()
            if re.search(rf"\b{name}\b", body)
        )
        return f"inline void use{index}({parameters}) {{ {body} }}"

    def user(self) -> str:
        rng = self.rng
        fields = " ".join(
            field.replace("@", f"f{index}")
            for index, field in enumerate(rng.sample(FIELDS, rng.choice([1, 1, 2])))
        )
        friend = rng.choice(FRIENDS) if rng.random() < 0.05 else ""
        special = rng.choice(SPECIAL_MEMBERS) if rng.random() < 0.5 else ""
        holder = f"struct Holder {{ {special} {fields} {friend} }};"
        declarations = rng.sample(DECLARATIONS, rng.choice([0, 0, 1, 2]))
        functions = [
            self.function(index)
            for index in range(rng.choice([1, 1, 2]) if rng.random() < 0.75 else 0)
        ]
        return " ".join([*declarations[:1], holder, *declarations[1:], *functions])

    def generate(self) -> int:
        self.cases = [(self.provider(), self.user()) for _ in range(self.count)]
        prelude = self.directory / "prelude.h"
        prelude.write_text(PRELUDE, encoding="utf-8")
        for case, (provider, _) in enumerate(self.cases):
            path = self.directory / f"x{case}.h"
            path.write_text(f"namespace n{case} {{ {provider} }}\n", encoding="utf-8")
        return self.count

    def source(self, name: str, cases: list[int], edits: dict[int, str]) -> Source:
        result = Source(['#include "prelude.h"'])
        for case in cases:
            result.append(name, edits.get(case, f'#include "x{case}.h"'), case)
            result.places[f"x{case}.h", 1] = case
        for case in cases:
            result.append(name, f"namespace n{case} {{ {self.cases[case][1]} }}", case)
        return result

    def edit(self, case: int, messages: list[str]) -> str:
        declared = {
            f"{match[1]} {match[2]};"
            for message in messages
            if (match := re.search(r"for (\w+) '(?:\w+::)*(\w+)'", message))
        }
        text = " ".join(sorted(declared))
        return f"namespace n{case} {{ {text} }}" if declared else ""

    def usual_edit(self, case: int) -> str:
        return f"namespace n{case} {{ struct X; }}"

    def describe(self, case: int, edit: str) -> str:
        provider, user = self.cases[case]
        return f"{provider}\n->\n{edit}\nused by\n{user}"
