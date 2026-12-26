# aobus-tidy

aobus-tidy adds [37 diagnostic-only checks](CHECKS.md) to clang-tidy. It can spot a bare pointer test in an `if` initializer, a string prefix search written with `find`, or an iterator comparison that only tests existence. It never rewrites your code.

Enable individual checks. Some overlap upstream LLVM checks, and policies such as discouraging function-level `[[nodiscard]]` may not suit your project.

[Examples](#three-focused-checks) · [Configuration](#configure-project-policy) · [CMake consumer](example/CMakeLists.txt) · [Contributing](CONTRIBUTING.md)

## Platforms

Build from source against **the same LLVM/Clang SDK as the clang-tidy host**. Use the same C++ standard library and ABI settings, and rebuild when the SDK changes. A matching version number alone is not enough. There are no prebuilt plugins.

| Platform     | Status                                                                                                                                               |
| ------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------- |
| Linux x86-64 | Tested with LLVM/Clang 23.1.3 and libstdc++.                                                                                                         |
| macOS arm64  | Experimental [CI job](https://github.com/czrocklee/aobus-tidy/actions/workflows/ci.yml). Requires a clang-tidy host that exports the plugin symbols. |
| Windows      | The CMake module does not support Windows. A statically linked host would need a separate build and test path.                                       |

## Versioning and compatibility

Releases are source-only and follow [Semantic Versioning](https://semver.org/), starting with `v0.1.0`. The plugin version is independent of LLVM's version. Rebuild against your [host SDK](#platforms) after an upgrade.

The public contract covers [check aliases and behavior](CHECKS.md), option names, types and defaults, the documented CMake and Bazel targets, and minimum toolchain requirements. Internal C++ names and exact diagnostic wording are not stable interfaces.

- Patch releases fix bugs such as false positives and crashes without intentionally adding diagnostics.
- Minor releases can add checks, options or new diagnostics. If you treat warnings as errors, run lint before updating your pin, especially if you enable `aobus-*`.
- Breaking changes, such as removing an alias or raising the minimum LLVM version, require a minor version bump during `0.x` and a major version bump from `1.0.0` onward.

## Build and run

**C++26 is private to the plugin.** The code you lint keeps its own language mode. For instance, the check that recommends `std::ranges::contains` stays silent in C++20.

Run the commands below from the source directory. `nix-shell --pure` provides the [pinned CI tools](shell.nix). Without Nix, install:

- CMake 3.30+ with C++26 support for your compiler, Ninja and a C++26 `clang++`.
- Matching LLVM and Clang development packages, clang-tidy headers and the clang-tidy executable. CMake requires LLVM 23 or newer; only 23.1.3 has been tested.
- For tests, Python 3.9+ (standard library only) and a C++ standard library with `std::expected` and `std::ranges::contains`.

If you have multiple SDKs, pass `-DLLVM_DIR=...`, `-DClang_DIR=...` and `-DAOBUS_TIDY_EXECUTABLE=...` to the configure command. Use that same clang-tidy executable in the examples. Neither Bazel nor an Aobus checkout is required.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
clang-tidy --load="$PWD/build/dev/libAobusTidy.so" --config='{}' \
  --checks='-*,aobus-modernize-lambda-params' test/modernize/aobus-modernize-lambda-params.cpp -- -std=c++23
```

The last command should report `omit empty parameter list '()' in lambda` on `[]() mutable`, the `()` after the template constraint and some others, but not on `[](...)` or before a trailing `requires` clause. Change `-std=c++23` to `-std=c++20` and the same input should have no warnings. To list all registered aliases, use `--checks='-*,aobus-*' --list-checks` instead of the check name, file and compiler flags.

CMake precompiles SDK headers only for the plugin. To disable this, configure with `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON`.

### Check a file in your project

Point `-p` at the directory containing your project's `compile_commands.json`, not the plugin's build directory. Choose a C++20 or later input for this example:

```sh
clang-tidy --load="$PWD/build/dev/libAobusTidy.so" --config='{}' \
  --checks='-*,aobus-modernize-use-starts-with' --warnings-as-errors='aobus-*' \
  -p /path/to/project/build /path/to/project/src/file.cpp
```

`--config='{}'` ignores project configuration. To use your own policy, add the desired aliases to your `.clang-tidy` and omit `--config` and `--checks`. Keep `--load`: naming a check does not load the plugin. `--warnings-as-errors='aobus-*'` makes these findings fail the command.

If your compiler wrapper injects include paths that are missing from the database, pass them explicitly with `--extra-arg=-isystem/path/to/include`, as in the [CMake example](example/CMakeLists.txt).

## Check the plugin itself

Use the standalone Ninja presets with `clang++` and a matching `clang-format`:

```sh
cmake --preset dev
cmake --build --preset check
```

`check` runs `format-check`, `self-lint` and CTest without rewriting sources. To apply the [Aobus style](.clang-format) and insert missing control-flow braces, run `cmake --build --preset format`. Both formatting targets cover [src/](src/) and the C++ [examples](example/), not the intentionally nonconforming [fixtures](test/). Review inserted braces before committing, especially around macros.

`self-lint` builds the plugin and applies the [STRICT policy](.clang-tidy) to every `.cpp` and `.h` in `src/` as a separate main file. It requires every custom alias and `readability-braces-around-statements` to be enabled. Warnings fail the run. The [driver](script/lint.py) removes CMake's forced precompiled headers from a temporary copy of the compilation database and uses each header's same-stem source command. Give new headers a matching `.cpp`. These rules apply only to this repository. Consumers choose their own checks and options.

For a shorter feedback cycle, choose the relevant command:

```sh
cmake --build --preset lint             # rebuild, then self-lint all files
cmake --build --preset dev              # rebuild before using the driver directly
python3 script/lint.py src/check/initialization/UseCtadCheck.cpp src/check/initialization/UseCtadCheck.h
ctest --preset dev -L '^aobus-modernize-use-ctad$'  # all tests for this check
ctest --preset dev                      # behavior, options, language gates and registry
```

The driver accepts `-j N` (default 4) and `-p BUILD_DIR` (default `build/dev`). The development targets are available only in a standalone Ninja or Unix Makefiles build with `BUILD_TESTING=ON`. `FetchContent` users do not need Python or clang-format to build the plugin.

## Configure project policy

Use clang-tidy's `CheckOptions`. Keys have the form `alias.Option`. For example, if `net::Pending<T>` aliases `net::Promise<T>`, configure the underlying template, not the alias or a particular specialization:

```yaml
Checks: "-*,aobus-readability-async-function-naming,aobus-readability-result-naming-convention"
CheckOptions:
  aobus-readability-async-function-naming.TaskTypes: "net::Promise;net::Job"
  aobus-readability-async-function-naming.Suffix: Later
  aobus-readability-result-naming-convention.ResultTypes: "net::Outcome;net::Status"
  aobus-readability-result-naming-convention.ShortName: out
  aobus-readability-result-naming-convention.Suffix: Outcome
  aobus-readability-result-naming-convention.MemberPrefix: "m_"
```

Here `net::Pending<int> fetchAsync()` is flagged, `fetchLater()` is accepted and `other::Promise<int>` is unrelated. `net::Status out` and `net::Outcome<int> readOutcome` are accepted. List options replace the defaults. Use semicolons except for `SourceRoots`, which takes a JSON array encoded as a string. Use qualified declaration names without template arguments. For `ManagedPointerTypes`, start names with `::` to anchor the clang AST match at global scope.

Inspect defaults or check your configuration before running the plugin:

```sh
clang-tidy --load="$PWD/build/dev/libAobusTidy.so" --config='{}' --checks='-*,aobus-*' --dump-config
clang-tidy --load="$PWD/build/dev/libAobusTidy.so" --config-file=/path/to/project/.clang-tidy --verify-config
```

The [catalog](CHECKS.md) covers all 37 aliases, including 18 configurable checks. The [tests](test/) pair each configurable check's default behavior with a custom profile. They round-trip the options through `--dump-config`, check the line, alias and required message of each warning, and reject unexpected warnings.

## Three focused checks

### `aobus-implicit-bool-conversion-in-init` (C++17)

`if (auto p = lookup(); p)` tests the variable just declared. Make the test explicit: `p != nullptr` for pointers and member pointers, or `n != 0` for integral and floating-point conversions. This complements `readability-implicit-bool-conversion`, which skips this bare-variable pattern in LLVM 23.1.3. A `bool`, `!p`, a different variable or an explicit comparison does not trigger this check. A conversion visible only after template instantiation is not enough to recommend a comparison.

### `aobus-modernize-use-starts-with` (C++20)

Prefer `s.starts_with(key)` to `s.find(key) == 0`, and `!s.starts_with(key)` for `!= 0`. Either operand order works. The check targets standard strings and string views with standard character traits. It skips derived receivers, which can inherit `find` but hide `starts_with`. The search must start at a provable zero. With an explicit count, the needle must be a literal of exactly that length with no embedded NUL. The check skips custom class needles and braced lists, which `starts_with` can interpret differently, and does not infer a count from a single template instantiation.

For example, `std::string_view{"a"}.find("a\0b", 0, 3) == 0` is false, but `starts_with("a\0b")` is true. LLVM 23.1.3's `modernize-use-starts-ends-with` suggests that change. If you prefer this narrower rule, disable the upstream check for the same code; loading this plugin does not suppress another check's fixes.

### `aobus-modernize-use-ranges-any-of` (C++20)

When only existence matters, express it without an iterator. For a named range `r` and predicate `p`:

| Comparison                                  | Recommendation               |
| ------------------------------------------- | ---------------------------- |
| `std::ranges::find_if(r, p) != r.end()`     | `std::ranges::any_of(r, p)`  |
| `std::ranges::find_if(r, p) == r.end()`     | `std::ranges::none_of(r, p)` |
| `std::ranges::find_if_not(r, p) == r.end()` | `std::ranges::all_of(r, p)`  |
| `std::ranges::find_if_not(r, p) != r.end()` | `!std::ranges::all_of(r, p)` |

Keep any projection argument. The end accessor must refer to the same range, via a member, `std::end` or `std::ranges::end`. A range can be a variable, a structured binding or a stable field path such as `store.items`. `other.items.end()` is not the end of `store.items`, even though both paths use the same field declaration. Clang determines which `end` function the algorithms call for a custom range. The check is silent about a comparison with the result of another function, such as `range.end<1>()`, a separate `cend()`, or `range.Base::end()` if that function is virtual. Repeated calls such as `next()`, overloaded `operator->`, unrelated free `end` functions and iterator-pair overloads stay quiet.

For these algorithm checks, a resolved template instantiation can trigger a diagnostic. The two checks for range comparisons are silent if the recommendation does not work for another instantiation in the same translation unit. Before changing generic code, check whether it also works for the other types the code accepts. A comparison written in a macro argument, such as `CHECK(s.find(key) == 0)`, is examined; one that the macro body completes is not.

These three checks take no custom options. Use normal clang-tidy suppressions such as `// NOLINTNEXTLINE(aobus-modernize-use-ranges-any-of)`.

## Try a pinned source archive

Use [FetchContent with URL_HASH](example/CMakeLists.txt) to build the `AobusTidy` module and invoke the explicit `lint-good` or `lint-bad` target. These targets rerun even when the application's objects are up to date. Per-compile `CXX_CLANG_TIDY` alone can skip unchanged sources after a plugin upgrade.

To reproduce the native CI check, run `nix-shell --pure --run './script/check-archive.sh'`. Without Nix, run `./script/check-archive.sh` with the development tools above, Bash 4+, GNU tar, gzip, GNU coreutils and diffutils. It builds the extracted source, runs `check`, verifies that repacking produces identical bytes and runs the packaged consumer. `./script/package.sh` only creates `dist/aobus-tidy.tar.gz` and its `.sha256` file.

For a downloaded archive, obtain the trusted SHA-256 independently and run:

```sh
./example/smoke.sh /path/to/aobus-tidy.tar.gz "$TRUSTED_SHA256"
```

The example builds the application in C++20. Expect Ninja to report that `lint-bad` failed. The script succeeds only when `lint-good` passes and `lint-bad` reports all four selected checks, including the `Later` suffix from [the consumer profile](example/.clang-tidy). A compiler error or crash does not count. Look for `lint-good passed and lint-bad reported all four checks.` and exit status zero.

## Embed the checks in a Bazel host

Set `strip_prefix` to the archive's top-level directory: `aobus-tidy` for `script/package.sh` or, for example, `aobus-tidy-0.1.0` for GitHub's `v0.1.0` source archive. Make `@rules_cc` available to its [BUILD file](BUILD.bazel). Compile the sources as C++26 with the host's LLVM flags. For an external repository named `aobus_tidy`, put `@aobus_tidy//:sources` and `@aobus_tidy//:module` in a `cc_library`'s `srcs`, add `@aobus_tidy//:headers` and the host SDK to its `deps` and set `alwayslink = True`. Otherwise the linker can silently discard the [registration unit](src/Module.cpp) and leave the host with no Aobus checks. Alternatively, compile `@aobus_tidy//:module` directly into the final binary or plugin instead of putting it in the static library.

Your own module can register additional checks without including any of this project's headers. If you register the shared aliases yourself, omit `@aobus_tidy//:module`. Do not load a second implementation of the same aliases.

Derived from [Aobus](https://github.com/czrocklee/Aobus) under the [MIT license](LICENSE).
