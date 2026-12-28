# Troubleshooting

First separate the host, the policy and the input. From the Aobus source directory, use the clang-tidy executable selected in the [test configuration](getting-started.md#build-and-load):

```sh
clang-tidy --version
clang-tidy --load="${plugin:?Set plugin to the absolute .so or .dylib path}" \
  --config='{}' --checks='-*,aobus-*' --list-checks
```

## The plugin will not load

- **Bazel cannot find the SDK or rejects it.** Check `command -v clang clang-tidy llvm-config`, `clang-tidy --version` and `llvm-config --version`. Select a matching LLVM 23 release SDK. Check `CC` and `CLANG_INCLUDE_DIR` on [Linux](getting-started.md#linux) or pass the [macOS flags](getting-started.md#macos) from the native shell. Rebuild `//:plugin` before loading it directly.
- **CMake cannot find LLVM or Clang, or reports a version mismatch.** Select `LLVM_DIR`, `Clang_DIR` and `AOBUS_TIDY_EXECUTABLE` from one SDK. Use a fresh build directory when switching compilers or SDKs. Check the paths CMake selected, not just the first executable on `PATH`.
- **The host reports an undefined symbol, an ignored load request or a crash.** Verify the absolute file path, architecture, host SDK, C++ standard library and ABI settings. Rebuild the module after changing any of them. A matching `--version` string alone doesn't guarantee compatibility. On macOS the host must export the symbols needed by plugins. See [platform support](../../README.md#platforms).
- **No check names start with `aobus-`.** Check the load error before editing `.clang-tidy`. With a [Bazel host](integration.md#bazel-host), verify that the registration unit was linked and retained. Do not register the same check names twice.

## The check loads but reports nothing

1. Reproduce the [known lambda warning](getting-started.md#reproduce-one-warning) with the same executable. No project headers are needed. If that works, the plugin is running.
2. Inspect `--list-checks`, `--explain-config` and `--dump-config` for the actual file. A later `-*` can remove an earlier selection. `--config='{}'` bypasses project settings. An option in `CheckOptions` or a name in `WarningsAsErrors` does not enable a check.
3. Look at the language mode of the **input file**. For example, `std::ranges::contains` suggestions need C++23. The plugin's C++26 build mode has no effect here.
4. For a header, decide whether a [direct header run](integration.md#headers) is required. For checks that report in included headers, review the header filter, system-header classification and any `NOLINT` at the reported location.
5. Compare your code with the [reference examples](../../CHECKS.md), including the cases meant to stay quiet. A macro body, an unresolved type or two different viable return categories can prevent a recommendation. Try a small example without those differences.

## The compiler cannot find headers or definitions

Use the application's `compile_commands.json`, generated for the intended target and build configuration. Run code generation first. If you supplied a trailing `--`, clang-tidy uses the flags after it instead of the database. For a wrapper that injects system directories, supply the missing paths with `--extra-arg` as described in [Command line](integration.md#command-line). Resolve compiler errors before interpreting missing warnings.

## An option has no effect

Use `--verify-config` to check the full option key (for example, `aobus-readability-async-function-naming.Suffix`), then inspect its effective value with `--dump-config`. Check the [option index](checks/README.md) for the expected format. A semicolon list, a JSON string and a filename are not interchangeable. A type option may require the underlying class template rather than the alias used at the call site. Run an actual translation unit to catch configuration diagnostics that name verification alone cannot detect.

## Two checks disagree, or CI fails unexpectedly

Compare the names in brackets. Run each check alone with `--config='{}'` and `--checks='-*,full-check-name'`, then restore the project options. An upstream rule may recommend a change an Aobus check deliberately avoids. See [policy overlaps](adoption.md#choose-one-policy-for-each-overlap). A warning promoted to an error by `WarningsAsErrors` is different from a `clang-diagnostic-error` compiling the source.

If the disagreement survives a minimal example with the intended flags, [report the two diagnostics](../../CONTRIBUTING.md) and the code that should be accepted.

[User manual](README.md) · [Configuration](configuration.md)
