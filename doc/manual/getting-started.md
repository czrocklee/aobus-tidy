# Getting started

Build the plugin once for the clang-tidy executable that will load it. Then test the installation on a file with a known diagnostic before trying your own project.

## Choose a toolchain

Use **the same LLVM/Clang SDK, C++ standard library and ABI settings as the host**. A matching version number alone is not sufficient. See [supported platforms](../../README.md#platforms) before choosing a host. There are no prebuilt modules.

On Linux x86-64, start `nix-shell --pure` in the source directory for the [pinned tools](../../shell.nix). Without Nix, install:

- Bazel 9.2.0 and Git. For the CMake alternative, use Ninja and CMake 3.30 or newer instead.
- A C++26-capable `clang++` and a standard library with `std::ranges::contains`.
- Matching LLVM and Clang development packages, clang-tidy headers and the clang-tidy executable. The Bazel [plugin rule](https://github.com/czrocklee/aobus-toolchain/blob/4a853c12cd3844f7f7e441f3fb78057635001512/rules/llvm/README.md#linux-and-macos-plugins) requires a release LLVM 23 SDK. Check that `llvm-config --cxxflags` explicitly reports both the exception setting (`-fexceptions` or `-fno-exceptions`) and the libstdc++ ABI (`-D_GLIBCXX_USE_CXX11_ABI=0` or `=1`). CMake accepts LLVM 23 or newer.
- For tests, Python 3.9 or newer (standard library only) and C++23 standard library headers with `std::expected`. The Bazel formatting check also needs a matching clang-format.

C++26 is a private build requirement of the plugin. **Keep the language mode of your own code.** For example, the lambda check below needs C++23, but the prefix check works with C++20.

## Build and load

### Linux

From a Linux x86-64 checkout or extracted archive, put `clang`, `clang++`, `clang-tidy` and `llvm-config` from one SDK on `PATH`. If Clang headers are installed separately, set `CLANG_INCLUDE_DIR` to the absolute include directory containing `clang-tidy/`.

```sh
export CC=clang
bazel build //:plugin
bazel test //test:check
plugin="$PWD/bazel-bin/plugin/libAobusTidy.so"
clang-tidy --load="$plugin" --config='{}' --checks='-*,aobus-*' --list-checks
```

### macOS

Use a native Intel or ARM64 shell on macOS 15, Xcode, Git and Python 3.9 or newer. Do not run the ARM64 build under Rosetta. In Bash, set `TOOLCHAIN` to a checkout of [aobus-toolchain](https://github.com/czrocklee/aobus-toolchain) at the commit pinned in `MODULE.bazel`. From the aobus-tidy root, install the matching Bazel and LLVM binaries once into an empty directory:

```bash
native="$HOME/.local/share/aobus-tidy/llvm-23.1.7-$(uname -m)"
python3 "$TOOLCHAIN/script/native-tools.py" "macos-$(uname -m)" "$native"
```

For each new shell, set `native` to that directory, then run:

```bash
export PATH="$native/llvm/bin:$native:$PATH"
export CLANG_INCLUDE_DIR="$native/llvm/include"
source script/macos.sh
bazel build "${macos_flags[@]}" //:plugin
bazel test "${macos_flags[@]}" //test:check
plugin="$PWD/bazel-bin/plugin/libAobusTidy.dylib"
clang-tidy --load="$plugin" --config='{}' --checks='-*,aobus-*' --list-checks
```

Keep the SDK directory for as long as you use the plugin. Pass the [macOS flags](../../script/macos.sh) to subsequent Bazel commands so they select the same Clang, Xcode sysroot and linker. The host must export the plugin symbols.

To include the standalone Bazel example in the [full check](../../README.md#check-the-plugin-itself), run `./script/check-bazel.sh` in the same Bash shell.

### CMake

For the standalone CMake alternative, use these commands instead:

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
plugin="$PWD/build/dev/libAobusTidy.so"
clang-tidy --load="$plugin" --config='{}' --checks='-*,aobus-*' --list-checks
```

For CMake with several SDKs, append `-DLLVM_DIR=/path/to/lib/cmake/llvm`, `-DClang_DIR=/path/to/lib/cmake/clang` and `-DAOBUS_TIDY_EXECUTABLE=/path/to/clang-tidy` to the **configure** command. Use that same executable instead of `clang-tidy` throughout this manual. To disable precompiled SDK headers, add `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON` when configuring. This affects only the plugin build.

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
