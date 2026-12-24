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
