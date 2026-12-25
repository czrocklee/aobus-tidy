// SPDX-License-Identifier: MIT

// warn: omit empty parameter list
auto task = []() mutable { return 1; };
auto read = [](int x) { return x; };
auto empty = [] {};

auto constrained = []<class T> requires (sizeof(T) > 1)
    // warn: omit empty parameter list
    () { return sizeof(T); };
auto variadic = [](...) {};
template <class T> auto trailing = []() requires (sizeof(T) > 1) {};
auto attributed = []() [[clang::annotate_type("callback")]] {};
#define EMPTY_PARAMETERS ()
auto generated = [] EMPTY_PARAMETERS {};
// Without (), the first argument of format would be the lambda itself.
auto formatted = []() [[gnu::format(printf, 1, 2)]] { return 1; };
// warn: omit empty parameter list
auto called = [] [[gnu::noinline]] () { return 1; };
// warn: omit empty parameter list
auto specified = []() mutable noexcept(noexcept(1 + 1)) -> int { return 1; };
#define NOINLINE [[gnu::noinline]]
auto hidden = []() NOINLINE { return 1; };

// Another configuration can define the parameter.
#define DEBUG_PARAMETER
#define VOID void
auto conditional = [](DEBUG_PARAMETER) {};
auto generatedVoid = [](VOID) {};
// warn: omit empty parameter list '(void)'
auto cStyle = [](void) {};
// warn: omit empty parameter list '()'
auto commented = [](/* none */) {};
auto configured = [](
#ifdef CONFIGURED
                    int value
#endif
                  ) {};
