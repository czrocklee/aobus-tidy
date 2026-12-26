# SPDX-License-Identifier: MIT

"""Class templates with random constructors and deduction guides.

Without the template arguments, the variable must still have the same type.
"""

from harness import Rewrite, RewriteBatch

TYPES = [
    *("T", "T const&", "T&&", "T*", "T const*", "T&"),
    *("std::initializer_list<T>", "std::initializer_list<X>"),
    *("X", "X const&", "Y", "W<T>", "W<T> const&", "..."),
    *("W<T const>", "W<T&> const&", "W<T*>", "T (&)[2]", "T const (&)[2]"),
]
SECOND_TYPES = ["U", "U const&", "U", "U*"]
MEMBER_TEMPLATE_TYPES = ["V", "V&&", "V const&", "V*"]
GUIDE_HEADS = ["class T", "class T", "class T, class U", "class T, class U = T", ""]
CONSTRAINTS = ["", "", "", " requires (sizeof(T) > 4)", " requires (sizeof(T) > 1)"]
GUIDE_TYPES = [
    *("X", "X const&", "T", "T const&", "T&&", "T*", "T const*", "T&"),
    *("std::initializer_list<T>", "W<T>"),
    *("W<T const>", "W<T&> const&", "T const (&)[2]"),
]
PLAIN_GUIDE_TYPES = ["X", "X const&", "Y", "std::initializer_list<X>", "X&&"]
ARGUMENTS = [
    *("x", "X{}", "cx", "std::move(x)", "&x", "&cx", "{x}"),
    *("y", "Y{}", "z", "wx"),
    *("xs", "cxs", "wcx", "wrx", "wpx"),
]
SPECIALIZATIONS = [
    *("X", "X", "X", "Y", "X*", "W<X>", "X const*", "Z"),
    *("X const", "X&", "X const&", "X&&", "X[2]", "X const[2]"),
]
FORMS = [
    *("C{} v{{{}}};", "C{} v{{{}}};", "C{} v({});", "C{} v = {{{}}};"),
    *("auto v = C{}{{{}}};", "auto v = C{}({});"),
]


class CtadBatch(RewriteBatch):
    alias = "aobus-modernize-use-ctad"
    count = 1200
    prelude = """
#include <initializer_list>
#include <type_traits>
#include <utility>
struct X { int v; }; struct Y { Y(X); Y(); }; struct Z : X { };
template<class T> struct W { W(); W(T); };
inline X x; inline X const cx{}; inline Y y; inline Z z; inline W<X> wx;
inline X xs[2]{}; inline X const cxs[2]{};
inline W<X const> wcx{cx}; inline W<X&> wrx{x}; inline W<X*> wpx;
"""

    def join(self, choices: list[str], count: int) -> str:
        return ", ".join(self.rng.choice(choices) for _ in range(count))

    def constructor(self, types: list[str], count: int) -> str:
        head = self.rng.choice(["", "", "", "explicit ", "template<class V> "])
        if "template" in head:
            types = types + MEMBER_TEMPLATE_TYPES
        return f"{head}C({self.join(types, count)});"

    def guide(self, count: int, argument_count: int) -> str:
        head = self.rng.choice(GUIDE_HEADS)
        types = GUIDE_TYPES if head else PLAIN_GUIDE_TYPES
        results = ["X", "Y", "X", "W<X>"]
        if head:
            results = ["T", "T", "T*", "X", "Y", "W<T>"]
            head = f"template<{head}>{self.rng.choice(CONSTRAINTS)} "
        if "class U" in head:
            types = types + ["U", "U", "U const&"]
            results.append("U")
        head += self.rng.choice(["", "", "explicit "])
        result = self.join(results, argument_count)
        return f"{head}C({self.join(types, count)}) -> C<{result}>;"

    def make(self) -> Rewrite:
        rng = self.rng
        has_second = rng.random() < 0.35
        types = TYPES + SECOND_TYPES if has_second else TYPES
        head = "class T, class U" if has_second else "class T"
        if rng.random() < 0.15:
            head += " = X"
        argument_count = 2 if has_second else 1
        count = rng.choice([2, 2, 1] if has_second else [1, 1, 1, 2])
        constructors = " ".join(
            self.constructor(types, count) for _ in range(rng.choice([1, 1, 2, 3]))
        )
        early, late = "", ""
        for _ in range(rng.choice([0, 1, 1, 2, 3])):
            guide = self.guide(count, argument_count)
            # Deduction only sees the guides above it.
            if rng.random() < 0.1:
                late += f" {guide}"
            else:
                early += f" {guide}"
        arguments = self.join(ARGUMENTS, rng.choice([count, count, count, count + 1]))
        written = f"<{self.join(SPECIALIZATIONS, argument_count)}>"
        form = rng.choice(FORMS)

        def program(template_arguments: str) -> str:
            return (
                f"template<{head}> struct C {{ {constructors} }};{early} "
                f"{form.format(template_arguments, arguments)} "
                f"static_assert(std::is_same_v<decltype(v), C{written}>);{late}"
            )

        return Rewrite(program(written), {"instead of explicit": program("")})
