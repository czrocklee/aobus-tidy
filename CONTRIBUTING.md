# Contributing to aobus-tidy

For a missed warning or a false positive, include a small compilable example, the check alias and options, and the expected diagnostic or reason to stay silent. Include the language mode, OS, standard library and `clang-tidy --version`. If loading fails, include how you selected the LLVM and Clang SDKs. Remove private paths and unrelated project code.

## Change a check

1. Start with the [catalog](CHECKS.md). Add a positive example and the closest case that must stay quiet to `test/<alias>.cpp` or `test/<alias>.h`. Reproduce a regression with the old plugin before changing the matcher.
2. Mark each expected warning with `// warn: required message fragment` on the same line or on its own line immediately above. Use one warning per line. Pick text that distinguishes the intended advice from a wrong recommendation, such as `any_of` versus `none_of`. A final `$` matches the end of the message. Where the column matters, write `// warn at token: fragment`: the warning must point to the first `token` on its line. The [runner](test/verify.py) also checks the file, line and alias. Missing, duplicate and unmarked warnings fail the test. The macOS job runs the same cases with libc++, so guard what only one standard library accepts, for example with `#ifndef _LIBCPP_VERSION`. If a case needs several files, compiler flags, another target or a broken configuration, add it to `test/scenarios/<alias>.txt`; [scenario.py](test/scenario.py) describes the format.
3. Use resolved declarations, types and object identity. Check whether changing the suggested expression can affect overload selection, value categories, evaluation count or side effects. Do not model the rules of the language again: the comparisons in [src/semantics/](src/semantics/) let Clang analyze the suggested expression. Call them from `onEndOfTranslationUnit()`, because the analysis can add declarations to the AST, and stay silent unless the answer is `Same`. For advice that changes more than an expression, `compileVariant()` compiles the translation unit again with other text, `takeSnapshot()` describes its declarations, values and selected functions for a comparison, and `CompletenessWatcher` reports where Clang looked at a missing definition without a visible effect. Neither proves that the meaning is the same, so treat what they cannot describe as a difference. This doubles the time for the file, so rule out hopeless cases first. A matcher that visits template instantiations sees the same code once for each of them, and a different answer for one of them must silence the others: pass all findings to `reportUnanimous()` in [src/support/Instantiations.h](src/support/Instantiations.h). In a template that nothing instantiates, types can be missing: `getType()`, `getDestroyedType()` and similar functions then return null. Keep checks diagnostic-only. Put project-specific vocabulary in clang-tidy `CheckOptions`, not in the defaults.
4. For a new check, put its `.cpp` and `.h` together under [src/](src/) in `modernize/`, `readability/`, `naming/` or `policy/`. Use `clang::tidy::aobus`. Keep helpers with their callers; reserve `support/` for helpers shared across groups and `semantics/` for code that uses `clang::Sema`. Register the alias in [src/Module.cpp](src/Module.cpp) and document it in the catalog.
5. For a configurable check, add `test/<alias>.json` with short keys and string values for every option. The registry test compares these keys with the plugin's full option inventory. Use `@FIXTURE_DIR@` for paths relative to the fixture. Implement `storeOptions`: the runner applies the configuration returned by `--dump-config`. Add a `.cpp` or `.h` under `test/defaults/` with the same alias and no JSON file. Choose examples that would fail if the override were ignored.
6. Select a language mode in [test/CMakeLists.txt](test/CMakeLists.txt). Fixtures default to C++23. For a language gate, run the same marked input at the threshold and below it with `--silent`; `add_language_gate` does both for `test/language/<alias>.cpp`. Keep the triggering expression legal in both modes. To test a configuration exemption, `--silent-without OptionName` removes one override and expects no diagnostics.

## Verify a change

Use the [build prerequisites](README.md#build-and-run) or enter the pinned development environment with `nix-shell --pure`. Run these commands from the repository root:

```sh
cmake --preset dev
cmake --build --preset format           # rewrites plugin and example C++ files
cmake --build --preset dev
ctest --preset dev -R 'use-starts-with|registry'
cmake --build --preset check
```

Replace `use-starts-with` with a substring of the test names you need. Check the selected names with `ctest --preset dev -N`: language and scope tests may have shorter names than their aliases. Rebuild before running CTest directly. The `dependent-code` test runs all checks over [templates that nothing instantiates](test/dependent/code.h) and fails if one of them crashes; add new kinds of expressions there. The [full check](README.md#check-the-plugin-itself) also lints each header as a main file without the SDK precompiled header. Do not bulk-format fixtures: line breaks, macro spelling and comments can be part of the input.

After changing `use-ctad`, `local-initialization-style`, `braced-initialization` or `strict-forward-declaration`, also run the matching target of the [fuzzer](test/fuzz/fuzz.py): `ctad`, `local-style`, `braces` or `forward`. CI does not run it.

```sh
python3 test/fuzz/fuzz.py ctad
```

It writes random programs, applies the advice they get and compiles them again. For `ctad`, the variable must keep its type. For `local-style` and `braces`, the same constructor must be selected, temporaries must end at the same time, and no member may become unset. For `forward`, the header must still compile, and Clang must generate the same LLVM IR for each function and variable that both versions define, including those of a second header and functions that return the layout of the class. Each run prints a new seed; pass it with `--seed` to repeat the run. `--plugin` selects another build of the plugin, for example to confirm that the old one fails. Add wrong advice to the fixture before fixing it. No findings only means that the [generators](test/fuzz/) did not write a failing program, so extend them with the constructs that a change handles. `--unreported 5` prints programs that the advice would also fit.

For changes to the SDK, packaging or consumer example, run the [archive check](README.md#try-a-pinned-source-archive) from a clean checkout. Update the file list in `script/package.sh` when adding new kinds of inputs. The archive is built from the working tree, not from a Git revision.

The repository uses the Aobus [formatting rules](.clang-format) and [STRICT checks](.clang-tidy). Both formatting targets enable `InsertBraces` on top of the checked-in style. Self-lint requires MIT license headers. Keep consumer settings in [example/.clang-tidy](example/.clang-tidy) and fixture options in `test/`.

## CI and compatibility

[GitHub Actions](https://github.com/czrocklee/aobus-tidy/actions/workflows/ci.yml) checks pull requests, pushes to `main` and manual runs. Linux also checks Python, shell, workflow and Bazel files. Both native jobs test the extracted source and the C++20 consumer. A failure on one platform does not cancel the other. The Linux job saves the source archive and checksum for inspection, not a plugin binary or a release.

When updating [the Nix pin](shell.nix), change the revision and its unpacked SHA-256 together. Verify the selected compiler, headers, formatter and clang-tidy host come from the intended toolchain. Include the results for each platform actually tested in the pull request. Call out any changes to aliases, options, defaults, language requirements or diagnostic behavior.

## Publish a release

1. Choose the next [version](README.md#versioning-and-compatibility). Wait for both CI jobs to pass on the exact commit to release.
2. Tag that commit as `vX.Y.Z` and push the tag. Download GitHub's source tarball for the tag and run the [consumer smoke test](README.md#try-a-pinned-source-archive) with its SHA-256. The CI archive has different contents and a different checksum.
3. Publish a GitHub Release for that tag using GitHub's source archives. Note any new diagnostics, breaking changes and migration steps. Do not attach plugin binaries.
