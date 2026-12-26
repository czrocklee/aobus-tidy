# Contributing to aobus-tidy

For a missed warning or a false positive, include a small compilable example, the check alias and options, and the expected diagnostic or reason to stay silent. Include the language mode, OS, standard library and `clang-tidy --version`. If loading fails, include how you selected the LLVM and Clang SDKs. Remove private paths and unrelated project code.

## Change a check

Start with the [catalog](CHECKS.md) and [naming and file ownership](doc/development/naming-convention.md). Reproduce a regression with the old plugin before changing the matcher. For a new check, use `clang::tidy::aobus`, register the alias in [src/Module.cpp](src/Module.cpp) and document it in the catalog.

### Add a test

Start with `test/<feature>/<alias>.cpp` or `.h`. Add a positive example and the closest case that must stay quiet. The [runner](script/verify.py) checks the file, line, alias and message. Missing, duplicate and unmarked warnings fail the test.

- Put `// warn: required message fragment` on the target line or immediately above it. Use one warning per line. Distinguish the intended advice from a wrong recommendation, such as `any_of` versus `none_of`. A final `$` matches the end of the message.
- Use `// warn at token: fragment` to require the column of the first `token` on the target line.
- The macOS job runs the same cases with libc++. Guard what only one standard library accepts, for example with `#ifndef _LIBCPP_VERSION`.

When a check needs more inputs, move its single file to `test/<feature>/<alias>/default.cpp` or `default.h`. [CTest](test/CMakeLists.txt) discovers these sibling files:

| Input | Purpose |
| --- | --- |
| `custom.cpp` or `custom.h` | Override every option, one `// option: Key=Value` line per short key. Use `@FIXTURE_DIR@` for the file's directory. See [CTAD](test/initialization/aobus-modernize-use-ctad/custom.cpp). |
| `since-cxxNN.cpp` | Require warnings at C++NN and silence in the previous standard. Keep the triggering expression legal in both modes. |
| `cxxNN.cpp` | Run only in C++NN, for example `cxx03.cpp`. |
| `scenario.txt` | Set up multiple files, compiler flags, a different target or an invalid configuration. See the [scenario format](script/scenario.py). |

Default and custom inputs run in C++23 unless [test/CMakeLists.txt](test/CMakeLists.txt) selects another mode. Reuse an input with `--silent` to test a lower standard or `--silent-without OptionName` to remove one override and require silence. The registry test compares the custom keys with the plugin's option inventory. Implement `storeOptions`: the runner applies the configuration returned by `--dump-config`. Choose examples that would fail if the override were ignored.

### Decide when to warn

Keep checks diagnostic-only. Put project-specific vocabulary in clang-tidy `CheckOptions`, not in the defaults. Use resolved declarations, types and object identity. Check whether a suggestion could change overload selection, value categories, evaluation count or side effects.

- Let Clang analyze alternative expressions. Run [semantic queries](src/analysis/SemaQuery.h) from `onEndOfTranslationUnit()` because they can add declarations to the AST. For [equivalence comparisons](src/analysis/Equivalence.h), stay silent unless the answer is `Same`.
- For changes beyond an expression, the [forward-declaration check](src/check/header/forward-declaration/) uses `compileVariant()` to recompile the translation unit, `takeSnapshot()` to compare declarations, values and selected functions, and `CompletenessWatcher` to detect queries about missing definitions. Treat what they cannot describe as a difference. Each attempt costs about as much as the original compilation, so rule out hopeless cases first.
- When a matcher visits template instantiations, a different answer in one must silence the others. The [algorithm checks](src/check/algorithm/Instantiations.h) pass all findings to `reportUnanimous()`. In uninstantiated templates, `getType()`, `getDestroyedType()` and similar functions can return null.

## Verify a change

Use the [build prerequisites](README.md#build-and-run) or enter the pinned development environment with `nix-shell --pure`. Run these commands from the repository root:

```sh
cmake --preset dev
cmake --build --preset format           # rewrites plugin and example C++ files
cmake --build --preset dev
ctest --preset dev -L '^aobus-modernize-use-starts-with$'
ctest --preset dev -R '^registry$'
cmake --build --preset check
```

Replace the alias after `-L` to run every test for one check, including language modes and scenarios. Add `-N` to preview the selection. Rebuild before running CTest directly. The `dependent-code` test runs all checks over [templates that nothing instantiates](test/dependent/code.h) and fails if one of them crashes; add new kinds of expressions there. The [full check](README.md#check-the-plugin-itself) also lints each header as a main file without the SDK precompiled header. Do not bulk-format fixtures: line breaks, macro spelling and comments can be part of the input.

After changing `use-ctad`, `local-initialization-style`, `braced-initialization` or `strict-forward-declaration`, also run the matching target of the [fuzzer](script/fuzz/fuzz.py): `ctad`, `local-style`, `braces` or `forward`. CI does not run it.

```sh
python3 script/fuzz/fuzz.py ctad
```

It writes random programs, applies the advice they get and compiles them again. For `ctad`, the variable must keep its type. For `local-style` and `braces`, the same constructor must be selected, temporaries must end at the same time, and no member may become unset. For `forward`, the header must still compile, and Clang must generate the same LLVM IR for each function and variable that both versions define, including those of a second header and functions that return the layout of the class. Each run prints a new seed; pass it with `--seed` to repeat the run. `--plugin` selects another build of the plugin, for example to confirm that the old one fails. Add wrong advice to the fixture before fixing it. No findings only means that the [generators](script/fuzz/) did not write a failing program, so extend them with the constructs that a change handles. `--unreported 5` prints programs that the advice would also fit.

For changes to the SDK, packaging or consumer example, run the [archive check](README.md#try-a-pinned-source-archive) from a clean checkout. Update the file list in `script/package.sh` when adding new kinds of inputs. The archive is built from the working tree, not from a Git revision.

The repository uses the Aobus [formatting rules](.clang-format) and [STRICT checks](.clang-tidy). Both formatting targets enable `InsertBraces` on top of the checked-in style. Self-lint requires MIT license headers. Keep consumer settings in [example/.clang-tidy](example/.clang-tidy) and fixture options in `test/`.

## CI and compatibility

[GitHub Actions](https://github.com/czrocklee/aobus-tidy/actions/workflows/ci.yml) checks pull requests, pushes to `main` and manual runs. Linux also checks Python, shell, workflow and Bazel files. Both native jobs test the extracted source and the C++20 consumer. A failure on one platform does not cancel the other. The Linux job saves the source archive and checksum for inspection, not a plugin binary or a release.

When updating [the Nix pin](shell.nix), change the revision and its unpacked SHA-256 together. Verify the selected compiler, headers, formatter and clang-tidy host come from the intended toolchain. Include the results for each platform actually tested in the pull request. Call out any changes to aliases, options, defaults, language requirements or diagnostic behavior.

## Publish a release

1. Choose the next [version](README.md#versioning-and-compatibility). Wait for both CI jobs to pass on the exact commit to release.
2. Tag that commit as `vX.Y.Z` and push the tag. Download GitHub's source tarball for the tag and run the [consumer smoke test](README.md#try-a-pinned-source-archive) with its SHA-256. The CI archive has different contents and a different checksum.
3. Publish a GitHub Release for that tag using GitHub's source archives. Note any new diagnostics, breaking changes and migration steps. Do not attach plugin binaries.
