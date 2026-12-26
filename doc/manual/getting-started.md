# Getting started

Build the plugin once for the clang-tidy executable that will load it. Then test the installation on a file with a known diagnostic before trying your own project.

## Choose a toolchain

Use **the same LLVM/Clang SDK, C++ standard library and ABI settings as the host**. A matching version number alone is not sufficient. See [tested platforms](../../README.md#platforms) before choosing a host. There are no prebuilt modules.

From the Aobus source directory, `nix-shell --pure` starts a shell with the [pinned tools](../../shell.nix). For a standalone `dev` build without Nix, install:

- Ninja and CMake 3.30 or newer with C++26 support for the installed `clang++`.
- A C++26-capable `clang++` and a standard library with `std::ranges::contains`.
- Matching LLVM and Clang development packages, clang-tidy headers and the clang-tidy executable. CMake requires LLVM 23 or newer; the tested version is 23.1.3.

The `dev` preset enables tests, so CMake also needs Python 3.9 or newer (standard library only). The standard library headers that clang-tidy uses to parse the C++23 test fixtures must provide `std::expected`.

C++26 is a private build requirement of the plugin. **Keep the language mode of your own code.** For example, the lambda check below needs C++23, but the prefix check works with C++20.

## Build and load

Run these commands from the Aobus source directory, either an extracted archive or a checkout:

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
plugin="$PWD/build/dev/libAobusTidy.so"
clang-tidy --load="$plugin" --config='{}' --checks='-*,aobus-*' --list-checks
```

If you have several SDKs, append `-DLLVM_DIR=/path/to/lib/cmake/llvm`, `-DClang_DIR=/path/to/lib/cmake/clang` and `-DAOBUS_TIDY_EXECUTABLE=/path/to/clang-tidy` to the **configure** command. Use that same executable instead of `clang-tidy` throughout this manual. To disable precompiled SDK headers, add `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON` when configuring. This affects only the plugin build.

Expect the tests to pass and `--list-checks` to include `aobus-modernize-lambda-params`. The commands below use the absolute `plugin` path set above. If your generator uses a different module filename, use the path it produced. A standalone `dev` build records the selected executable and module on the first two lines of `build/dev/lint-tools.txt`.

## Reproduce one warning

This [test input](../../test/modernize/aobus-modernize-lambda-params.cpp) needs no standard library headers or build database:

```sh
clang-tidy --load="$plugin" --config='{}' \
  --checks='-*,aobus-modernize-lambda-params' \
  test/modernize/aobus-modernize-lambda-params.cpp -- -std=c++23
```

Look for `omit empty parameter list '()' in lambda` on `[]() mutable` and after the template constraint. The check skips `[](...)` and a parameter list before a trailing `requires` clause. Now rerun with `-std=c++20`: the same file should receive no Aobus warnings. This is the [language gate](checks/modernize/aobus-modernize-lambda-params.md), not a failed load.

`--config='{}'` bypasses the repository's policy, `-*` clears the current check selection and the following name enables just this check. Arguments after `--` go to the compiler. A warning normally leaves the exit code at zero. To make the command fail on Aobus findings, put `--warnings-as-errors='aobus-*'` before the filename.

[User manual](README.md) · [Choose a policy](configuration.md) · [Check a real project](integration.md) · [Troubleshooting](troubleshooting.md)
