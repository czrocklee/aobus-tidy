# SPDX-License-Identifier: MIT

"""Classes with random constructors or members, initialized in every form.

The old and the new form must select the same constructor and end the lifetime of
temporaries at the same time.
"""

import re

from harness import Rewrite, RewriteBatch

VALUE_TYPES = [
    *("int", "long", "short", "double", "bool", "unsigned", "int*", "char const*"),
    *("std::nullptr_t", "std::string_view", "X", "X const&", "X&&", "Y", "Z"),
    *("E", "F"),
]
LIST_TYPES = [
    f"std::initializer_list<{element}>"
    for element in (
        *("int", "long", "double", "bool", "int*", "char const*"),
        *("X", "std::string_view"),
    )
]
ARGUMENTS = [
    *("0", "1", "0L", "1L", "1.5", "true", "false", "'c'", '"s"', "nullptr"),
    *("300", "-1", "x", "X{}", "y", "Y{}", "z", "A", "F::B", "n", "l", "&n", "p"),
    *("{}", "{1}", "{1, 2}", "{x}", "{0}", '{"s"}', "{nullptr}", "sv"),
    *("C{}", "other"),
]
# T counts its destructor calls in d. The members of an aggregate can refer to it.
TEMPORARIES = [
    *("T{&d}", "T{&d}.id", "{T{&d}}", "R{T{&d}}", "R(T{&d})", "t", "1", "x"),
]
MEMBERS = {
    "int": ["{1}"],
    "long": ["{1}"],
    "short": ["{1}"],
    "double": ["{1}"],
    "char const*": ["{nullptr}"],
    "X": ["{}"],
    "Y": ["{}"],
    "R": ["{}"],
    "F": ["{}"],
    "std::array<int, 2>": ["{}"],
    "T": ["{nullptr}"],
    "T const&": [" = none", " = T{nullptr}"],
    "int const&": [" = none.id"],
    "Leaf": ["{}", " = source.leaf"],
    "W": ["{}", " = source", "{source}"],
}
PARAMETERS = "long l, X x, Y y, Z z, int n"
LOCALS = 'int d = 0; T t{nullptr}; int* p = nullptr; std::string_view sv = "v";'
# In these, @ stands for the initializer.
NEW = (
    "auto* q = new C@; auto& v = *q; "
    "struct G { C* g; constexpr ~G() { delete g; } } g{q};"
)
MEMBER = (
    f"struct H {{ C c; constexpr H({PARAMETERS}, int& d, T const& t, int* p, "
    "std::string_view sv) : c@ {} } h{l, x, y, z, n, d, t, p, sv}; auto& v = h.c;"
)


class InitializationBatch(RewriteBatch):
    count = 700
    prelude = """
#include <array>
#include <initializer_list>
#include <string_view>
#include <utility>
struct X { constexpr X() = default; constexpr X(int) {} constexpr operator long() const { return 7; } };
struct Y { constexpr operator int() const { return 3; } constexpr operator char const*() const { return "y"; } };
struct Z { constexpr explicit operator int() const { return 3; } int z = 0; };
enum E { A }; enum class F { B };
struct T { int* d; int id = 5; constexpr ~T() { if (d) ++*d; } };
inline constexpr T none{nullptr};
struct R { T const& t = none; };
struct Leaf { int value; constexpr Leaf() : value{42} {} constexpr Leaf(Leaf const&) {} };
struct W { Leaf leaf; };
inline constexpr W source{};
constexpr int read(int value) { return value; }
constexpr int read(Leaf const& leaf) { return leaf.value; }
constexpr int read(W const& w) { return w.leaf.value; }
"""

    def aggregate(self) -> str:
        members = []
        for index in range(self.rng.choice([1, 1, 2, 3])):
            member = self.rng.choice(list(MEMBERS))
            default = self.rng.choice(["", self.rng.choice(MEMBERS[member])])
            members.append(f"{member} f{index}{default};")
        return f"struct C {{ {' '.join(members)} }};"

    def constructors(self) -> str:
        rng = self.rng
        is_inherited = rng.random() < 0.25
        name = "B" if is_inherited else "C"
        text = ""
        for index in range(1, rng.choice([1, 2, 2, 3]) + 1):
            body = f" : selected{{{index}}} {{}} "
            if rng.random() < 0.1:
                head = "explicit " if rng.random() < 0.3 else ""
                text += f"template <class U> constexpr {head}{name}(U){body}"
                continue
            head = "explicit " if rng.random() < 0.35 else ""
            parameters = rng.choice(VALUE_TYPES + LIST_TYPES)
            if rng.random() < 0.25:
                parameters += f", {rng.choice(VALUE_TYPES)}{rng.choice([' = {}', ''])}"
            text += f"constexpr {head}{name}({parameters}){body}"
        if rng.random() < 0.4:
            text += f"constexpr {name}() : selected{{99}} {{}} "
        text = f"struct {name} {{ {text}int selected = 0; }};"
        return text + " struct C : B { using B::B; };" if is_inherited else text

    def make(self) -> Rewrite:
        rng = self.rng
        is_aggregate = rng.random() < 0.3
        declaration = self.aggregate() if is_aggregate else self.constructors()
        arguments = [
            rng.choice(
                TEMPORARIES if is_aggregate and rng.random() < 0.5 else ARGUMENTS
            )
            for _ in range(rng.choice([0, 1, 1, 1, 1, 2]))
        ]
        written, edits = self.forms(arguments)
        other = "C other{}; " if "other" in arguments or "C{}" in arguments else ""
        value = "d" if is_aggregate else "v.selected"
        # Zero-initialization sets even a member that its constructor leaves unset. The
        # compiler rejects a constant that reads an unset one.
        if is_aggregate and rng.random() < 0.5:
            readable = re.findall(r"\b(?:int|Leaf|W) (f\d)", declaration)
            value = " + ".join([value, *(f"read(v.{name})" for name in readable)])

        def function(name: str, statements: str) -> str:
            return (
                f"constexpr int {name}({PARAMETERS}) {{ {LOCALS} {other}{statements} "
                f"(void)&v; return {value}; }} "
                f"constexpr int {name}_result = {name}(5, X{{}}, Y{{}}, Z{{}}, 4);"
            )

        text = f"{declaration} {function('before', written)}"
        return Rewrite(
            text,
            {
                fragment: f"{text} {function('after', statements)} "
                "static_assert(after_result == before_result);"
                for fragment, statements in edits.items()
            },
        )

    def forms(self, arguments: list[str]) -> tuple[str, dict[str, str]]:
        """The initialization of v, and what each message asks for."""
        raise NotImplementedError


class LocalStyleBatch(InitializationBatch):
    alias = "aobus-modernize-local-initialization-style"

    def forms(self, arguments: list[str]) -> tuple[str, dict[str, str]]:
        form = self.rng.choice(
            [
                *("C v(@);", "C v{@};", "C v = {@};", "C v = @;"),
                *("C v = C(@);", "C v = C{@};", "C v;"),
            ]
        )
        joined = ", ".join(arguments) if "@" in form else ""
        written = form.replace("@", joined)
        if form == "C v = @;" and len(arguments) == 1 and joined.startswith("{"):
            # The braces in C v = {1}; become those of C{1}.
            joined = joined[1:-1]
        return written, {
            "'auto v = Type{...}'": f"auto v = C{{{joined}}};",
            "'auto v = Type(...)'": f"auto v = C({joined});",
        }


class BracesBatch(InitializationBatch):
    alias = "aobus-modernize-braced-initialization"

    def forms(self, arguments: list[str]) -> tuple[str, dict[str, str]]:
        form = self.rng.choice(["C v@;", "C v@;", "auto v = C@;", NEW, MEMBER])
        joined = ", ".join(arguments)
        return form.replace("@", f"({joined})"), {
            "use brace initialization": form.replace("@", f"{{{joined}}}")
        }
