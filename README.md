# aobus-tidy

Aobus is an opinionated modern C++ linter. It adds 37 diagnostic-only checks to clang-tidy, covering names, API design, initialization, algorithms, header dependencies and layout. Aobus never rewrites your code.

[User manual](doc/manual/README.md) · [Check catalog](CHECKS.md) · [Option index](doc/manual/checks/README.md) · [CMake example](example/CMakeLists.txt) · [Bazel example](example/BUILD.bazel) · [Contributing](CONTRIBUTING.md)

## Three focused checks

| Instead of | Consider | Check |
| --- | --- | --- |
| `if (auto p = lookup(); p)` | `if (auto p = lookup(); p != nullptr)` for a raw pointer | [Explicit condition](doc/manual/checks/readability/aobus-implicit-bool-conversion-in-init.md) · C++17 |
| `text.find("test") == 0` | `text.starts_with("test")` | [Prefix search](doc/manual/checks/algorithm/aobus-modernize-use-starts-with.md) · C++20 |
| `std::ranges::find_if(items, pred) != items.end()` | `std::ranges::any_of(items, pred)` | [Predicate search](doc/manual/checks/algorithm/aobus-modernize-use-ranges-any-of.md) · C++20 |

Enable the conventions you want. For example, the author prefers reserving `[[nodiscard]]` for resource owners rather than marking individual functions. You can adopt the search checks without adopting that policy. See [The Aobus style](doc/manual/style-guide.md) for the reasoning and [Reading diagnostics](doc/manual/diagnostics.md) for how to weigh a suggestion.

## Platforms

Build from source against **the same LLVM/Clang SDK as the clang-tidy host**. Use the same C++ standard library and ABI settings, and rebuild when the SDK changes. A matching version number alone is not enough. There are no prebuilt plugins.

| Platform | Status |
| --- | --- |
| Linux x86-64 | Supported with LLVM/Clang 23.1.3 and libstdc++. |
| macOS 15 Intel and ARM64 | Supported with the [native LLVM 23.1.7 SDK](doc/manual/getting-started.md#macos), libc++ and Xcode. Both architectures must pass [CI](https://github.com/czrocklee/aobus-tidy/actions/workflows/ci.yml) before release. |
| Windows x64 | [Bazel static host](doc/manual/getting-started.md#windows-x64) with MSVC and LLVM 23.1.3. No DLL, `--load` or CMake plugin. |

## Build and run

On Windows, [build and run `aobus-tidy.exe`](doc/manual/getting-started.md#windows-x64) instead of loading a plugin. On macOS, follow the [native build instructions](doc/manual/getting-started.md#macos). On Linux, enter `nix-shell --pure` in the source directory for the [pinned tools](shell.nix) or install the [build prerequisites](doc/manual/getting-started.md#choose-a-toolchain). Building the plugin requires C++26. You do not need to change your project’s C++ standard to lint it with Aobus.

```sh
# Linux x86-64
export CC=clang
bazel build //:plugin
bazel test //test:check
plugin="$PWD/bazel-bin/plugin/libAobusTidy.so"
clang-tidy --load="$plugin" --config='{}' \
  --checks='-*,aobus-modernize-lambda-params' \
  test/modernize/aobus-modernize-lambda-params.cpp -- -std=c++23
```

Expect warnings about removable empty lambda parameter lists. Change `-std=c++23` to `-std=c++20` and the same input should be quiet. See [Getting started](doc/manual/getting-started.md) for SDK selection and [Troubleshooting](doc/manual/troubleshooting.md) if the plugin does not load.

### Check a file in your project

Point `-p` at the directory containing **your project's** `compile_commands.json`. Choose a C++20 or later input for this example:

```sh
clang-tidy --load="$plugin" --config='{}' \
  --checks='-*,aobus-modernize-use-starts-with' --warnings-as-errors='aobus-*' \
  -p /path/to/project/build /path/to/project/src/file.cpp
```

`--config='{}'` ignores project configuration. For a `.clang-tidy` that already selects your checks, omit `--config` and `--checks` but keep `--load`. See [integration](doc/manual/integration.md) for headers, CMake and CI.

## Configure project policy

Choose a [check](CHECKS.md). Under `CheckOptions`, join the full check name and the option name with a dot, as in `aobus-readability-async-function-naming.Suffix`. The [option index](doc/manual/checks/README.md) links to the accepted values, defaults and example configurations for each configurable check. See [Configuration](doc/manual/configuration.md) for an example that combines two naming rules with an LLVM check.

Review [overlapping policies](doc/manual/adoption.md#choose-one-policy-for-each-overlap) before enabling whole families. Bazel consumers can pair `@aobus_tidy//:plugin` with [`@aobus_tidy//:options`](doc/manual/integration.md#bazel-plugin) or configure individual checks. Loading the plugin alone does not enable them. This project's self-lint adds an MIT license requirement to the shared options.

## Try a pinned source archive

Download the source `.tar.gz` for a [GitHub release](https://github.com/czrocklee/aobus-tidy/releases) and obtain its trusted SHA-256 independently. The smoke tests use Python 3.9 or newer to verify the diagnostics. From the source directory, replace `ARCHIVE` with the file path and `SHA256` with the digest:

```sh
./script/check-bazel.sh ARCHIVE SHA256  # Bazel
./example/smoke.sh ARCHIVE SHA256       # CMake FetchContent
```

The Bazel test verifies the archive before extracting it. Use an archive containing the [Bazel example](example/MODULE.bazel) and lockfile. On Linux it uses GCC for the SDK-free build and Clang for analysis. For archives that ship `options.bzl`, it also runs `lint-options` with the [shared options](doc/manual/integration.md#bazel-plugin).

Both tests build C++20 samples. Expect `lint-bad` to fail: the script succeeds only when `lint-good` passes and `lint-bad` reports all four selected checks, including the `Later` suffix from the [consumer profile](example/.clang-tidy). Look for `lint-good passed and lint-bad reported all four checks.` and exit status zero.

## Build with Bazel

After [building the plugin](#build-and-run), check registration with `clang-tidy --load="$plugin" --config='{}' --checks='-*,aobus-*' --list-checks`.

The plugin, static host and tests are manual. `bazel build //...` skips them and does not need an LLVM SDK. Recursive builds and `bazel test //test:check` still load `//lint` and require a toolchain with [shared options support](doc/manual/integration.md#bazel-plugin). The full suite combines `//test:fixtures` (the same cases as CTest), `//test:self-lint` (`//lint` for independent source and header checks and `//test:lint-policy` for the license policy) and `//plugin:format_check`. None needs a CMake build.

`bazel run //plugin:format` formats [src/](src/) and the C++ [examples](example/) with the [pinned toolchain](MODULE.bazel) style. It skips the intentionally nonconforming [fixtures](test/). Review the inserted control-flow braces, especially around macros.

Use [`@aobus_tidy//:plugin`](doc/manual/integration.md#bazel-plugin) on Linux and macOS, [`@aobus_tidy//:host`](doc/manual/integration.md#windows-host) on Windows, or [embed the sources](doc/manual/integration.md#bazel-host) in your own host. Do not register the checks twice.

## Check the plugin itself

On Windows, use the [static host checks](doc/manual/getting-started.md#windows-x64). On Linux and macOS, run `./script/check-bazel.sh` without arguments to build the plugin from the working tree, run the full `//test:check` suite and verify the C++20 example as a separate Bazel module.

For the [standalone CMake build](CMakeLists.txt), use the Ninja presets with `clang++`, then test the C++20 consumer against the local checkout:

```sh
cmake --preset dev
cmake --build --preset check
./example/smoke.sh
```

CMake `check` runs `self-lint` and CTest but no longer checks formatting. Replace the former CMake `format` target with `bazel run //plugin:format` and `format-check` with `bazel test //plugin:format_check`.

CMake `self-lint` uses [.clang-tidy](.clang-tidy) to apply STRICT to every `.cpp` and `.h` in `src/` as a separate main file. It requires every Aobus check and `readability-braces-around-statements` to be enabled. Warnings fail the run. The [driver](script/lint.py) removes CMake's forced precompiled headers from a temporary copy of the compilation database and uses each header's same-stem source command. Give new headers a matching `.cpp`. The [STRICT fixture](test/strict.cpp) exercises interactions between checks.

```sh
cmake --build --preset lint             # rebuild, then self-lint all files
cmake --build --preset dev              # rebuild before using the driver directly
python3 script/lint.py src/check/initialization/UseCtadCheck.cpp src/check/initialization/UseCtadCheck.h
ctest --preset dev -L '^aobus-modernize-use-ctad$'  # all tests for this check
ctest --preset dev -R '^(registry|manual)$'        # fixture and documentation coverage
```

The driver accepts `-j N` (default 4) and `-p BUILD_DIR` (default `build/dev`). The development targets are available only in a standalone Ninja or Unix Makefiles build with `BUILD_TESTING=ON`. `FetchContent` users do not need Python or clang-format to build the plugin.

## Versioning and compatibility

Releases are source-only and follow [Semantic Versioning](https://semver.org/), starting with `v0.1.0`. The plugin version is independent of LLVM's version. Rebuild against your [host SDK](#platforms) after an upgrade.

The public contract covers [check names and behavior](CHECKS.md), option names, types and defaults, the documented CMake and Bazel targets, and minimum toolchain requirements. Internal C++ names and exact diagnostic wording are not stable interfaces.

- Patch releases fix bugs such as false positives and crashes without intentionally adding diagnostics.
- Minor releases can add checks, options or new diagnostics. If you treat warnings as errors, run lint before updating your pin, especially if you enable `aobus-*`.
- Breaking changes, such as removing a check name or raising the minimum LLVM version, require a minor version bump during `0.x` and a major version bump from `1.0.0` onward.

Derived from [Aobus](https://github.com/czrocklee/Aobus) under the [MIT license](LICENSE).
