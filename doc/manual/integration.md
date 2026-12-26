# Run Aobus in your project

Use the clang-tidy executable and absolute `plugin` path from [Getting started](getting-started.md#build-and-load). The code being checked needs its own compiler flags. Building Aobus does not tell clang-tidy where your project keeps its headers.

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

Run the example from the **Aobus source directory**. Supply the archive's trusted SHA-256 independently of the download:

```sh
cmake -S example -B build/consumer -G Ninja -DCMAKE_CXX_COMPILER=clang++ \
  -DAOBUS_TIDY_URL=/absolute/path/to/aobus-tidy.tar.gz \
  -DAOBUS_TIDY_SHA256="$TRUSTED_SHA256"
cmake --build build/consumer --target lint-good
cmake --build build/consumer --target lint-bad
```

`lint-good` should pass. `lint-bad` **should fail** with four diagnostics: implicit boolean conversion, prefix search, range search and async naming. For an automated pass/fail test, use the [archive smoke test](../../README.md#try-a-pinned-source-archive).

[`example/.clang-tidy`](../../example/.clang-tidy) sets `CheckOptions` but not `Checks`. For async naming, `TaskTypes` replaces the default types with `net::Job` and `Suffix` changes the required ending to `Later`. The lint targets in [`example/CMakeLists.txt`](../../example/CMakeLists.txt) load the plugin with `--load`, read those options with `--config-file`, select only the four checks with `--checks` and promote their warnings to errors with `--warnings-as-errors`.

When adapting the example:

- Use `--load=$<TARGET_FILE:AobusTidy>` and `${AOBUS_TIDY_EXECUTABLE}`. Make the lint target depend on `AobusTidy` and on targets that produce required inputs.
- Pass the application build directory with `-p` and enable `CMAKE_EXPORT_COMPILE_COMMANDS` before creating the targets you check.
- Prefer an explicit lint target when upgrading the plugin or changing policy. Per-compile `CXX_CLANG_TIDY` alone can skip unchanged application sources.

## Bazel host

The [Bazel package](../../BUILD.bazel) exposes files for embedding the checks in a host, not a ready-made clang-tidy executable. Set `strip_prefix` to the source archive's top-level directory: `aobus-tidy` for `script/package.sh`, or for example `aobus-tidy-0.1.0` for a GitHub `v0.1.0` archive. Provide `@rules_cc` and compile as C++26 with the host's LLVM flags.

For an external repository named `@aobus_tidy`, put `@aobus_tidy//:sources` and `@aobus_tidy//:module` in a `cc_library`'s `srcs` and `@aobus_tidy//:headers` plus the host SDK in `deps`. Use `alwayslink = True` so the linker keeps the [registration unit](../../src/Module.cpp), or compile `:module` directly into the final binary or plugin.

If your own module registers the same check names, omit `@aobus_tidy//:module`. You can register unrelated checks without including Aobus headers. Don't also load a plugin that registers the same names. For a statically linked host, verify the check names with `--checks='-*,aobus-*' --list-checks` **without** `--load`.

## Continuous integration

Pin the plugin source and host SDK together. Rebuild the module on the runner, verify the expected check names, then run the chosen project files even if their object files are cached. For example, after [configuring checks](configuration.md), this fails on enabled Aobus warnings in two translation units:

```sh
clang-tidy --load="$plugin" --config-file="$PWD/.clang-tidy" --verify-config
clang-tidy --load="$plugin" --warnings-as-errors='aobus-*' -p build src/read.cpp src/write.cpp
```

Also run main-file header checks separately where needed. A green build without any loaded checks is not evidence that the policy passed. Keep a [known warning](getting-started.md#reproduce-one-warning) as a smoke test when the toolchain changes.

[User manual](README.md) · [Rollout](adoption.md) · [Troubleshooting](troubleshooting.md)
