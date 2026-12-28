# Run Aobus in your project

On Windows x64, use the [static host](#windows-host) without `--load`. On Linux and macOS, use the clang-tidy executable and absolute `plugin` path from [Getting started](getting-started.md#build-and-load). The code being checked needs its own compiler flags. Building Aobus does not tell clang-tidy where your project keeps its headers.

## Command line

Run these examples from the **application** directory. If you use CMake with Ninja, configure the application with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON` and build any generated headers. Point `-p` at the directory containing the application's `compile_commands.json`, not at the plugin's build directory.

```sh
clang-tidy --load="$plugin" --config='{}' \
  --checks='-*,aobus-modernize-use-starts-with' \
  -p build src/file.cpp
```

Choose an input compiled as C++20 or later. `name.find("test") == 0` on a `std::string_view` should trigger the [prefix check](checks/algorithm/aobus-modernize-use-starts-with.md). For a [project policy](configuration.md) already in `.clang-tidy`, **omit** `--config='{}'` and `--checks`, not `--load`:

```sh
clang-tidy --load="$plugin" -p build src/file.cpp
```

If a compiler wrapper adds search paths missing from the database, add one `--extra-arg=-isystem/path/to/include` per directory, as in the [consumer example](../../example/CMakeLists.txt). Use `--extra-arg` to supplement the database. Use `--` followed by compiler flags **instead of** the database when checking a standalone input.

## Headers

A header filter controls which diagnostics you see from included files. It does not turn each included header into the main file. To inspect a header's own [function definitions](checks/header/aobus-readability-header-function-definition.md), [forward declarations](checks/header/aobus-strict-forward-declaration.md), [license](checks/header/aobus-license-header.md) or [include order](checks/header/aobus-include-convention.md), run it directly:

```sh
clang-tidy --load="$plugin" --config='{}' \
  --checks='-*,aobus-strict-forward-declaration,aobus-readability-header-function-definition' \
  include/catalog.h -- -x c++-header -std=c++20 -Iinclude
```

Supply the definitions, target and include directories that a real consumer uses. Don't rely on a forced precompiled header to make a public header self-contained. An include that appears unnecessary under one set of flags may matter under another.

The two checks in this command also look at the main file's extension. If you use `.ipp` for standalone headers, put this in your project's `.clang-tidy` and omit `--config='{}'` and `--checks` from the command above:

```yaml
Checks: '-*,aobus-strict-forward-declaration,aobus-readability-header-function-definition'
HeaderFileExtensions: ['', h, hh, hpp, hxx, ipp]
```

`HeaderFileExtensions` is a global clang-tidy setting, not a `CheckOptions` entry. The list replaces the defaults and can affect LLVM checks too. Give extensions without a leading dot. Both Aobus checks ignore case, so `ipp` also covers `.IPP`. LLVM 23's `misc-use-internal-linkage` compares extensions case-sensitively. If you use that check, list the exact spellings too, such as `hh` and `Hh`, to avoid suggestions to make inline header functions `static`.

## CMake

For an existing build, a separate lint target can use the command above. To build Aobus as a dependency, use the [complete C++20 example](../../example/CMakeLists.txt). It pins a source archive with `FetchContent` and `URL_HASH`. The consumer needs a C++26-capable compiler and matching SDK for the plugin, but not Python, clang-format, Bazel or a separate Aobus checkout.

From the **Aobus source directory**, run `./example/smoke.sh` to test the local checkout. The script uses Python 3.9 or newer to check the diagnostics. To try the targets individually with a GitHub source archive, supply its trusted SHA-256 independently of the download:

```sh
cmake -S example -B build/consumer -G Ninja -DCMAKE_CXX_COMPILER=clang++ \
  -DAOBUS_TIDY_URL=/absolute/path/to/aobus-tidy.tar.gz \
  -DAOBUS_TIDY_SHA256="$TRUSTED_SHA256"
cmake --build build/consumer --target lint-good
cmake --build build/consumer --target lint-bad
```

`lint-good` should pass. `lint-bad` **should fail** with four diagnostics: implicit boolean conversion, prefix search, range search and async naming. For an automated pass/fail test, use the [archive smoke test](../../README.md#try-a-pinned-source-archive).

The CMake and Bazel examples share [one policy](../../example/.clang-tidy). `Checks` selects just those four checks and `WarningsAsErrors` makes their findings fail the build. For async naming, `TaskTypes` replaces the default types with `net::Job` and `Suffix` changes the required ending to `Later`.

When adapting the example:

- Use `--load=$<TARGET_FILE:AobusTidy>` and `${AOBUS_TIDY_EXECUTABLE}`. Make the lint target depend on `AobusTidy` and on targets that produce required inputs.
- Pass the application build directory with `-p` and enable `CMAKE_EXPORT_COMPILE_COMMANDS` before creating the targets you check.
- Prefer an explicit lint target when upgrading the plugin or changing policy. Per-compile `CXX_CLANG_TIDY` alone can skip unchanged application sources.

## Bazel plugin

Use Bazel 9.2.0, Git and the [LLVM 23 plugin SDK](getting-started.md#choose-a-toolchain). The [shared options](../../options.bzl) and full Bazel suite require an `aobus_toolchain` revision that exports `clang_tidy_options` and `DEFAULT_CHECK_OPTIONS` from `//rules/analysis:defs.bzl`. If your toolchain pin predates those exports, use `@aobus_tidy//:plugin` with `config` or `extra_checks` in your own build. The [plugin](../../plugin/BUILD.bazel) loads independently of the [options package](../../lint/BUILD.bazel).

With a compatible toolchain, run `./script/check-bazel.sh` from the Aobus source directory in the [Linux development shell](../../shell.nix) or with the [native macOS tools](getting-started.md#macos). This builds the plugin and runs `//test:check` in the working tree before testing the [consumer](../../example/BUILD.bazel) as a separate module. The consumer builds both C++20 samples without a usable SDK, then loads the plugin for `lint-good`, `lint-options` and `lint-bad`. The first two should pass. The script succeeds when `lint-bad` reports the same four errors as in the CMake example.

If you currently build `AobusTidy` with `FetchContent`, the corresponding Bazel dependency is `@aobus_tidy//:plugin`. Pass the label to `clang_tidy` rather than constructing a `--load` path. The analysis action builds the plugin for the host and uses the application's compile flags. The source archive contains the plugin sources, not a prebuilt library. To keep a CMake application, you can instead [build the plugin separately](getting-started.md#build-and-load) and point `-p` at the application’s database.

In **your root module**, adapt [example/MODULE.bazel](../../example/MODULE.bazel):

- Pin `aobus_tidy` and `aobus_toolchain` independently. The example points `aobus_tidy` at its parent directory. Change `path` to your checkout or replace that override with a `git_override` for a published commit. Keep the toolchain override: Bazel ignores overrides in dependencies.
- The plugin declares its own SDK. The example also declares `local_llvm_sdk` for the analysis rule's default **host**. Use `dev_dependency = True` for that host if only your root uses it.
- Pass `--repo_env=PATH --repo_env=CC --repo_env=CLANG_INCLUDE_DIR --action_env=PATH` as in [`.bazelrc`](../../.bazelrc). Set `CC=clang` on Linux. On macOS, pass the [native compiler and SDK flags](getting-started.md#macos) to Bazel. When LLVM and Clang install headers separately, set `CLANG_INCLUDE_DIR` to the directory containing `clang-tidy/`.

To use the shared selection with the toolchain's per-file profiles, add both labels in `BUILD.bazel`:

```starlark
load("@aobus_toolchain//rules/analysis:defs.bzl", "clang_tidy")

clang_tidy(
    name = "lint",
    targets = [":app"],
    options = "@aobus_tidy//:options",
    plugin = "@aobus_tidy//:plugin",
)
```

Run `bazel build //:lint`. The `plugin` label loads the checks but does not enable them. The `options` label enables `aobus-*`, adjusts [overlapping LLVM checks](adoption.md#choose-one-policy-for-each-overlap) and treats warnings as errors. Unlike this repository's self-lint, the shared options accept any nonempty [SPDX identifier](checks/header/aobus-license-header.md). The example's `lint-options` target uses this combination on `good.cpp`.

To require MIT instead, load the macro at the top of `BUILD.bazel`, define a local target and change the lint rule to `options = ":project_options"`:

```starlark
load("@aobus_tidy//:options.bzl", "aobus_options")

aobus_options(
    name = "project_options",
    check_options = {"aobus-license-header.RequiredLicense": "MIT"},
)
```

`check_options` overrides individual strings. Set a key to `None` to remove it. Use `checks` for additional ordered globs or `warnings_as_errors = ""` to start in report-only mode. For files using the relaxed profile, the toolchain applies its exclusions after these options. It applies `extra_checks` last.

To add just one Aobus check to the LLVM defaults, omit `options` and use `extra_checks = ["aobus-implicit-bool-conversion-in-init"]`. To supply a self-contained policy like [the four-check example](../../example/.clang-tidy), use `config` without `options` or `profile`.

The pinned rule neither forwards `PROJECT_ROOT` (even with `--action_env=PROJECT_ROOT`) nor declares the JSON file named by `SpellingMap` as an input. If your policy needs either, [run clang-tidy directly](#command-line) with the [required paths](configuration.md#share-paths-across-checkouts).

The plugin, `:options` and lint targets are manual. Ordinary builds of `:module`, `:sources`, `:headers` and `:options` need no LLVM SDK. `bazel fetch --configure` and queries that follow the plugin's dependencies can still require the SDK.

## Windows host

Use the same two module pins as in the [Bazel example](../../example/MODULE.bazel). You can omit `local_llvm_sdk` for a Windows-only consumer. The `aobus_tidy` dependency declares `windows_llvm_sdk` itself. With the [PowerShell environment](getting-started.md#windows-x64) set up, run:

```powershell
& "$native\bazel.exe" build --show_result=2 --repo_env=WINDOWS_LLVM_SDK --repo_env=LLVM_COMPRESSION_LIBS '@aobus_tidy//:host' '@aobus_tidy//:options'
```

Save the absolute paths to the reported `aobus-tidy.exe` and `options.json` in `$tidy` and `$options` before changing directories. Run `& $tidy` with `"--config-file=$options"` or your own policy. If the compile commands lack Clang's builtin header path, add `"--extra-arg=-resource-dir=$native\llvm\lib\clang\23"`.

On MSVC targets in C++17 or earlier, Clang can skip the bodies of uninstantiated templates. To check them, pass `--extra-arg=-fno-delayed-template-parsing` to clang-tidy without changing the application build.

The Unix Bazel analysis rules do not replay MSVC commands. The [Windows consumer test](../../script/windows.py) invokes the host directly with C++20 flags, checks a clean input and requires all four expected errors from `bad.cpp` with the example policy.

## Bazel host

To build your own host instead of loading the plugin, use the [source targets](../../BUILD.bazel). Set `strip_prefix` to the source archive's top-level directory, for example `aobus-tidy-0.1.0` for GitHub's `v0.1.0` archive. Provide `@rules_cc` and compile as C++26 with the host's LLVM flags.

If your `http_archive` setup provides only `@rules_cc`, select the three root targets explicitly. Do not build or query `@aobus_tidy//...`: recursive patterns load subpackages that require `@aobus_toolchain`.

Put `@aobus_tidy//:sources` and `@aobus_tidy//:module` in a `cc_library`'s `srcs` and `@aobus_tidy//:headers` plus the host SDK in `deps`. Use `alwayslink = True` so the linker keeps the [registration unit](../../src/Module.cpp), or compile `:module` directly into the final binary or plugin.

If your own module registers the same check names, omit `@aobus_tidy//:module`. You can register unrelated checks without including Aobus headers. Don't also load a plugin that registers the same names. For a statically linked host, verify the check names with `--checks='-*,aobus-*' --list-checks` **without** `--load`.

## Continuous integration

Pin the plugin source and host SDK together. Rebuild the module on the runner, verify the expected check names, then run the chosen project files even if their object files are cached. For example, after [configuring checks](configuration.md), this fails on enabled Aobus warnings in two translation units:

```sh
clang-tidy --load="$plugin" --config-file="$PWD/.clang-tidy" --verify-config
clang-tidy --load="$plugin" --warnings-as-errors='aobus-*' -p build src/read.cpp src/write.cpp
```

Also run main-file header checks separately where needed. A green build without any loaded checks is not evidence that the policy passed. Keep a [known warning](getting-started.md#reproduce-one-warning) as a smoke test when the toolchain changes.

[User manual](README.md) · [Rollout](adoption.md) · [Troubleshooting](troubleshooting.md)
