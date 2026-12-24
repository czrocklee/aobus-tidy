# Contributing to aobus-tidy

For a missed warning or a false positive, include a small compilable example, the check alias and options, and the expected diagnostic or reason to stay silent. Include the language mode, OS, standard library and `clang-tidy --version`. If loading fails, include how you selected the LLVM and Clang SDKs. Remove private paths and unrelated project code.

## Change a check

1. Start with the [catalog](CHECKS.md). Add a positive example and the closest case that must stay quiet to `test/<alias>.cpp` or `test/<alias>.h`. Reproduce a regression with the old plugin before changing the matcher.
2. Mark each expected warning with `// warn: required message fragment` on the same line or on its own line immediately above. Use one warning per line. Pick text that distinguishes the intended advice from a wrong recommendation, such as `any_of` versus `none_of`. The [runner](test/verify.py) also checks the file, line and alias. Missing, duplicate and unmarked warnings fail the test.
3. Use resolved declarations, types and object identity. Check whether changing the suggested expression can affect overload selection, value categories, evaluation count or side effects. Keep checks diagnostic-only. Put project-specific vocabulary in clang-tidy `CheckOptions`, not in the defaults.
4. For a new check, put its `.cpp` and `.h` together under [src/](src/) in `modernize/`, `readability/`, `naming/` or `policy/`. Use `clang::tidy::aobus`. Keep helpers with their callers; reserve `support/` for helpers shared across groups. Register the alias in [src/Module.cpp](src/Module.cpp) and document it in the catalog.
5. For a configurable check, add `test/<alias>.json` with short keys and string values for every option. The registry test compares these keys with the plugin's full option inventory. Use `@FIXTURE_DIR@` for paths relative to the fixture. Implement `storeOptions`: the runner applies the configuration returned by `--dump-config`. Add a `.cpp` or `.h` under `test/defaults/` with the same alias and no JSON file. Choose examples that would fail if the override were ignored.
6. Select a language mode in [test/CMakeLists.txt](test/CMakeLists.txt). Fixtures default to C++23. For a language gate, run the same marked input at the threshold and below it with `--silent`. Keep the triggering expression legal in both modes. To test a configuration exemption, `--silent-without OptionName` removes one override and expects no diagnostics.

## Verify a change

Use the [build prerequisites](README.md#build-and-run) or enter the pinned development environment with `nix-shell --pure`. Run these commands from the repository root:

```sh
cmake --preset dev
cmake --build --preset format           # rewrites plugin and example C++ files
cmake --build --preset dev
ctest --preset dev -R 'use-starts-with|registry'
cmake --build --preset check
```

Replace `use-starts-with` with a substring of the test names you need. Check the selected names with `ctest --preset dev -N`: language and scope tests may have shorter names than their aliases. Rebuild before running CTest directly. The [full check](README.md#check-the-plugin-itself) also lints each header as a main file without the SDK precompiled header. Do not bulk-format fixtures: line breaks, macro spelling and comments can be part of the input.

For changes to the SDK, packaging or consumer example, run the [archive check](README.md#try-a-pinned-source-archive) from a clean checkout. Update the file list in `script/package.sh` when adding new kinds of inputs. The archive is built from the working tree, not from a Git revision.

The repository uses the Aobus [formatting rules](.clang-format) and [STRICT checks](.clang-tidy). Both formatting targets enable `InsertBraces` on top of the checked-in style. Self-lint requires MIT license headers. Keep consumer settings in [example/.clang-tidy](example/.clang-tidy) and fixture options in `test/`.

## CI and compatibility

[GitHub Actions](https://github.com/czrocklee/aobus-tidy/actions/workflows/ci.yml) checks pull requests, pushes to `main` and manual runs. Linux also checks Python, shell, workflow and Bazel files. Both native jobs test the extracted source and the C++20 consumer. A failure on one platform does not cancel the other. The Linux job saves the source archive and checksum for inspection, not a plugin binary or a release.

When updating [the Nix pin](shell.nix), change the revision and its unpacked SHA-256 together. Verify the selected compiler, headers, formatter and clang-tidy host come from the intended toolchain. Include the results for each platform actually tested in the pull request. Call out any changes to aliases, options, defaults, language requirements or diagnostic behavior.
