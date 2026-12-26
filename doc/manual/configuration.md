# Configuration

Loading, enabling and configuring a check are separate steps. `--load` makes its name available to the host. `Checks` selects it. `CheckOptions` changes how it behaves. Setting an option alone does not enable anything.

## Start with one check

Put this in your project's `.clang-tidy` to run only the Aobus async naming rule with a project-specific vocabulary:

```yaml
Checks: '-*,aobus-readability-async-function-naming'
CheckOptions:
  aobus-readability-async-function-naming.TaskTypes: 'net::Promise;net::Job'
  aobus-readability-async-function-naming.Suffix: 'Later'
```

The left side of each setting is the **full check name, a dot and the case-sensitive option name**. The right side is its value. The [reference page](checks/naming/aobus-readability-async-function-naming.md#options) shows only the short names in its table and the full keys in its YAML example.

```cpp
namespace net {
  template<class T> struct Promise {};
  template<class T> using Pending = Promise<T>;
  struct Job {};
}

net::Pending<int> fetchAsync(); // Warning: must end with Later.
net::Pending<int> fetchLater(); // Accepted.
net::Job& current();            // Borrowed task, not a new task result.
```

Configure `net::Promise`, not the alias `net::Pending` or a specialization such as `net::Promise<int>`. `other::Promise<int>` is unrelated. This list **replaces** the defaults: it no longer includes `std::future` or `std::shared_future`. To keep those, add their names to the list too.

## Combine with an existing policy

`Checks` processes comma-separated globs from left to right. `-*` removes everything selected so far. Don't paste that reset into the middle of an existing policy if you want to keep its checks. A command-line `--checks` adds to the file's selection in the same order.

```yaml
Checks: >-
  -*,
  bugprone-unused-return-value,
  aobus-readability-async-function-naming,
  aobus-readability-result-naming-convention
WarningsAsErrors: 'aobus-*'
CheckOptions:
  aobus-readability-async-function-naming.TaskTypes: 'net::Promise;net::Job'
  aobus-readability-async-function-naming.Suffix: 'Later'
  aobus-readability-result-naming-convention.ResultTypes: 'net::Outcome;net::Status'
  aobus-readability-result-naming-convention.ShortName: 'out'
  aobus-readability-result-naming-convention.Suffix: 'Outcome'
  aobus-readability-result-naming-convention.MemberPrefix: 'm_'
```

Here `net::Status out` and `net::Outcome<int> readOutcome` are accepted result names. Changing `Suffix` for results does not change `Later` for tasks. Only enabled Aobus checks become errors. `WarningsAsErrors` does not enable new checks. See [overlapping LLVM policies](adoption.md#choose-one-policy-for-each-overlap) before enabling a whole family.

## Check discarded locks at the call site

You can mark a guard type you own `[[nodiscard]]`, but you cannot change the declaration of `std::unique_lock`. To catch a discarded lock without annotating each factory, the repository's [STRICT configuration](../../.clang-tidy) uses LLVM's `bugprone-unused-return-value`. Loading Aobus or enabling [the Aobus attribute check](checks/modernize/aobus-modernize-nodiscard-usage.md) alone does **not** enable this policy.

```cpp
#include <mutex>

std::unique_lock<std::mutex> acquireLock(); // Returns a lock that owns the mutex.
void updateSharedState();

void unsafeUpdate() {
  acquireLock();       // Warning: the temporary releases the lock at the semicolon.
  updateSharedState(); // No longer protected by that lock.
}

void guardedUpdate() {
  auto const lock = acquireLock();
  updateSharedState(); // The lock stays alive through the call.
}
```

Keep the returned lock in scope for as long as you need the mutex. Writing `std::ignore = acquireLock();` would make the discard explicit, **not** extend the lock's lifetime.

LLVM 23's `bugprone-unused-return-value` misses a discarded lock in an `if` init-statement. In `if (acquireLock(); isReady())`, the temporary releases the mutex **before** `isReady()` runs. Write `if (auto const lock = acquireLock(); isReady())` to hold the lock through the condition and the selected branch.

To adopt just this part of STRICT, use the following standalone profile. `CheckedReturnTypes` **replaces** the list, so keep any patterns your project needs. The first five entries are the LLVM 23.1.3 defaults; the last matches four standard lock types. Check [the effective configuration](#inspect-the-effective-configuration) when upgrading LLVM.

```yaml
Checks: '-*,bugprone-unused-return-value'
CheckOptions:
  bugprone-unused-return-value.CheckedReturnTypes: '^::std::error_code$;^::std::error_condition$;^::std::errc$;^::std::expected$;^::boost::system::error_code$;^::std::(unique_lock|scoped_lock|lock_guard|shared_lock)$'
```

The added pattern matches `std::unique_lock`, `std::scoped_lock`, `std::lock_guard` or `std::shared_lock` returned **by value**, including through a type alias. A pointer or reference to a lock does not match. This checks for a discarded result, not whether the lock actually owns a mutex or protects the right code.

## Read option values

- Separate list entries with **semicolons**, not the commas used for `Checks`. An empty string is written `''`. Omitting the key uses its inherited or default value; explicitly clearing it can have a different effect. For example, an empty async `Suffix` disables the check, whereas an empty [optional prefix](checks/naming/aobus-readability-optional-naming-and-usage.md#options) leaves usage checks active.
- Names, prefixes, patterns and file paths have different matching rules. For [managed pointer types](checks/naming/aobus-readability-pointer-naming-convention.md#options), a leading `::` anchors a name at global scope. For a regular expression, YAML single quotes preserve backslashes.
- [SourceRoots](checks/portability/aobus-portability-explicit-path-conversion.md#options) takes a JSON array **inside a string**, for example `'["/work/app"]'`. [SpellingMap](checks/header/aobus-include-convention.md#options) takes the **filename** of a JSON document, not its contents.

## Share paths across checkouts

Use `${PROJECT_ROOT}` in `.clang-tidy` to share one configuration across different checkout locations. Set `PROJECT_ROOT` to the absolute checkout directory in the environment that starts clang-tidy, including in CI. For example, run `export PROJECT_ROOT="$PWD"` from the Aobus repository root to use the [sample include map](../../test/input/include-map.json):

```yaml
Checks: '-*,aobus-portability-explicit-path-conversion,aobus-include-convention'
CheckOptions:
  aobus-portability-explicit-path-conversion.SourceRoots: '["${PROJECT_ROOT}"]'
  aobus-portability-explicit-path-conversion.ExcludedPathPattern: '^vendor/'
  aobus-include-convention.SpellingMap: '${PROJECT_ROOT}/test/input/include-map.json'
```

The path check skips conversions in `vendor/` under that checkout. The include check reads the same map even if the compile command runs in a separate build directory. Neither option uses the directory containing `.clang-tidy` as its base.

Aobus expands `${NAME}` only in the `SpellingMap` filename and in each `SourceRoots` string **after** parsing the JSON array. Names must match `[A-Za-z_][A-Za-z0-9_]*`. You can use several variables in one path. Values are inserted once, without shell evaluation or further expansion. Write `$${NAME}` for a literal `${NAME}`. Other dollar signs, including `$NAME`, remain literal. The map's contents and regular expressions are not expanded.

A malformed reference or an unset or empty variable triggers a configuration diagnostic. A bad root produces a warning and is skipped; other valid roots still apply. A bad map filename is an error. `--dump-config` shows the original expressions, not the expanded paths. Run clang-tidy on a real file to verify the environment.

## Inspect the effective configuration

From your project directory, with `plugin` set to the [absolute module path](getting-started.md#build-and-load):

```sh
clang-tidy --load="$plugin" --config-file="$PWD/.clang-tidy" --verify-config
clang-tidy --load="$plugin" --config-file="$PWD/.clang-tidy" --list-checks
clang-tidy --load="$plugin" --config-file="$PWD/.clang-tidy" --dump-config
```

`--verify-config` checks recognized names, not every argument value. Run a real source file too: a malformed path expression or unknown threading rule may surface only then. Use `--explain-config` to see where a check was enabled. Omit `--config-file` and give clang-tidy a source file to test normal configuration discovery from that file's directory. To inspect plugin defaults independently of project settings:

```sh
clang-tidy --load="$plugin" --config='{}' --checks='-*,aobus-*' --dump-config
```

[User manual](README.md) · [Check catalog](../../CHECKS.md) · [Option index](checks/README.md) · [Run in your build](integration.md)
