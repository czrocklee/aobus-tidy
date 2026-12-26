# aobus-readability-member-order

Put `public` sections first, then `protected`, then `private`, so readers see the interface before implementation details. The check applies to C++ class and struct definitions in any language version. It checks access sections, not the order of members within a section.

## Examples

```cpp
class Before {
  int value; // Private by default.
public:      // Reported: public follows private.
  int read() const { return value; }
};

class After {
public:
  int read() const { return value; }
private:
  int value;
};

class Buffer {
  using Size = unsigned;
public:
  Size size() const; // The declaration needs Size first.
};
```

When moving a section, preserve access explicitly. In `After`, omitting `private:` would expose `value`.

## When the check stays silent

The check compares neighboring sections and reports the first out-of-order pair it considers movable in each definition. Consecutive labels with the same access count as one section. A named member before the first label starts a section with the default access. Macro-generated labels and members do not start sections. Template instantiations are not checked separately.

The check skips a pair when moving the later section ahead of its neighbor could break a dependency:

- A declaration needs an earlier type, constant or function, for example in a return type, an array bound or `decltype`. A use inside a member function body usually does not require this order, as `read()` shows. Calling a function whose return type needs deduction can still require its definition first.
- A name depends on an earlier `using` declaration. For example, moving `using Item = Entry<int>;` ahead of `using Left::Entry;` can make `Entry` ambiguous if two base classes declare that template.
- Both sections contain non-static data members. Declaration order determines construction order and, in reverse, destruction order.
- Both sections contain non-`constexpr` inline static data members that may run initialization or destruction code. Dependent types or initializers count here too. Simply declaring a static member defined elsewhere does not prevent a suggestion.

## Options

This check has no options.

[Check index](../../../../CHECKS.md) · [Test cases](../../../../test/readability/aobus-readability-member-order.cpp)
