# Contributing to aobus-tidy

For a missed warning or a false positive, include a small compilable example, the check name and options, and the expected diagnostic or reason to stay silent. Include the language mode, OS, standard library and `clang-tidy --version`. If loading fails, include how you selected the LLVM and Clang SDKs. Remove private paths and unrelated project code.

## Change a check

Start with the [catalog](CHECKS.md) and [check design guide](doc/development/check-design.md). State which style or design the check prefers and identify the closest case where that preference does not apply. Reproduce a regression with the old plugin before changing the matcher.

For a new check, follow [naming and file ownership](doc/development/naming-convention.md), use `clang::tidy::aobus`, register the alias in [src/Module.cpp](src/Module.cpp) and add a [reference page](#document-the-check).

### Add a test

Start with `test/<feature>/<check-name>.cpp` or `.h`. Add a positive example and the closest case that must stay quiet. The [runner](script/verify.py) checks the file, line, check name and message. Missing, duplicate and unmarked warnings fail the test.

- Put `// warn: required message fragment` on the target line or immediately above it. Use one warning per line. Distinguish the intended advice from a wrong recommendation, such as `any_of` versus `none_of`. A final `$` matches the end of the message.
- Use `// warn at token: fragment` to require the column of the first `token` on the target line.
- The macOS job runs the same cases with libc++. Guard what only one standard library accepts, for example with `#ifndef _LIBCPP_VERSION`.

When a check needs more inputs, move its single file to `test/<feature>/<check-name>/default.cpp` or `default.h`. [CTest](test/CMakeLists.txt) discovers these sibling files:

| Input | Purpose |
| --- | --- |
| `custom.cpp` or `custom.h` | Override every option, one `// option: Key=Value` line per short key. Use `@FIXTURE_DIR@` for the file's directory. See [CTAD](test/initialization/aobus-modernize-use-ctad/custom.cpp). |
| `since-cxxNN.cpp` | Require warnings at C++NN and silence in the previous standard. Keep the triggering expression legal in both modes. |
| `cxxNN.cpp` | Run only in C++NN, for example `cxx03.cpp`. |
| `scenario.txt` | Set up multiple files, compiler flags, a different target or an invalid configuration. The [scenario format](script/scenario.py) supports `header-extensions:` for the global extension list, `system-headers: true` to include system diagnostics, `env:` to set or unset a variable for one case and `@NUL@` in an option value. |

Default and custom inputs run in C++23 unless [test/CMakeLists.txt](test/CMakeLists.txt) selects another mode. Reuse an input with `--silent` to test a lower standard or `--silent-without OptionName` to remove one override and require silence. The registry test compares the custom keys with the plugin's option inventory. Implement `storeOptions`: the runner applies the configuration returned by `--dump-config`. Choose examples that would fail if the override were ignored.

If two checks disagree, add the spelling they should both accept to [test/strict.cpp](test/strict.cpp). The `strict-policy` test runs the repository's [full configuration](.clang-tidy) and fails on any warning. Keep the example that should warn in the individual check's fixture.

For a warning that depends on STRICT's configuration of an upstream check, use `test/strict/<check-name>.cpp` and register it with `verify.py --strict` in [test/CMakeLists.txt](test/CMakeLists.txt). The runner keeps the full policy but turns off warning promotion so it can match `// warn:` markers. See the [discarded lock cases](test/strict/bugprone-unused-return-value.cpp).

### Document the check

Add `doc/manual/checks/<feature>/<check-name>.md` under the same feature as the tests. Link the check name from the [check catalog](CHECKS.md). Start the page with `# ` and the full check name. Explain why the convention applies, the language requirement, an example that warns, the preferred form and the nearest case that stays quiet. Run the examples with the built plugin. See [async naming](doc/manual/checks/naming/aobus-readability-async-function-naming.md) for a configurable example.

Under `## Options`, write “This check has no options.” or give a table with `Option`, `Type` and `Default` columns. Use short option names and exact defaults in backticks, with `''` for an empty string. Explain matching, overrides, empty values and invalid input. List the settings in the [option index](doc/manual/checks/README.md) and include a complete `.clang-tidy` example in a `yaml` fence. Unlike fixture comments, the example must use full option keys. End the page with a single line of links separated by ` · `, starting with the check index.

The `manual` test compares the reference pages with `--list-checks` and `--dump-config`, checks local Markdown links and runs the YAML examples through `--verify-config` and an empty C++23 input. This catches configuration errors, not incorrect claims about what a C++ example does. Keep the corresponding diagnostics under test in the fixtures.

### Decide when to warn

Keep checks diagnostic-only. A design concern need not have a drop-in fix. When the advice assumes a change preserves behavior, check overload selection, value categories, evaluation count and side effects. Use resolved declarations, types and object identity. Put project-specific vocabulary in clang-tidy `CheckOptions`, not in the defaults.

- Let Clang analyze alternative expressions. Run [semantic queries](src/analysis/SemaQuery.h) from `onEndOfTranslationUnit()` because they can add declarations to the AST. For [equivalence comparisons](src/analysis/Equivalence.h), stay silent unless the answer is `Same`.
- For changes beyond an expression, the [forward-declaration check](src/check/header/forward-declaration/) uses `compileVariant()` to recompile the translation unit, `takeSnapshot()` to compare declarations, values and selected functions, and `CompletenessWatcher` to detect queries about missing definitions. Treat what they cannot describe as a difference. Each attempt costs about as much as the original compilation, so rule out hopeless cases first.
- When a matcher visits template instantiations, a different answer in one must silence the others. The [algorithm checks](src/check/algorithm/Instantiations.h) pass all findings to `reportUnanimous()`. In uninstantiated templates, `getType()`, `getDestroyedType()` and similar functions can return null.

## Verify a change

Use the [build prerequisites](doc/manual/getting-started.md#choose-a-toolchain) or enter the pinned development environment with `nix-shell --pure`. Run these commands from the repository root:

```sh
cmake --preset dev
cmake --build --preset format           # rewrites plugin and example C++ files
cmake --build --preset dev
ctest --preset dev -L '^aobus-modernize-use-starts-with$'
ctest --preset dev -R '^(registry|manual)$'
cmake --build --preset check
```

Replace the check name after `-L` to run every test for one check, including language modes and scenarios. Add `-N` to preview the selection. Rebuild before running CTest directly. The `dependent-code` test runs all checks over [templates that nothing instantiates](test/dependent/code.h) and fails if one of them crashes; add new kinds of expressions there. The [full check](README.md#check-the-plugin-itself) also lints each header as a main file without the SDK precompiled header. Do not bulk-format fixtures: line breaks, macro spelling and comments can be part of the input.

After changing `use-ctad`, `local-initialization-style`, `braced-initialization` or `strict-forward-declaration`, also run the matching target of the [fuzzer](script/fuzz/fuzz.py): `ctad`, `local-style`, `braces` or `forward`. CI does not run it.

```sh
python3 script/fuzz/fuzz.py ctad
```

It writes random programs, applies the advice they get and compiles them again. For `ctad`, the variable must keep its type. For `local-style` and `braces`, the same constructor must be selected, temporaries must end at the same time, and no member may become unset. For `forward`, the header must still compile, and Clang must generate the same LLVM IR for each function and variable that both versions define, including those of a second header and functions that return the layout of the class. Each run prints a new seed; pass it with `--seed` to repeat the run. `--plugin` selects another build of the plugin, for example to confirm that the old one fails. Add wrong advice to the fixture before fixing it. No findings only means that the [generators](script/fuzz/) did not write a failing program, so extend them with the constructs that a change handles. `--unreported 5` prints programs that the advice would also fit.

For changes to the SDK, packaging or consumer example, run the [archive check](README.md#try-a-pinned-source-archive) from a clean checkout. Update the file list in `script/package.sh` when adding new kinds of inputs. The archive is built from the working tree, not from a Git revision.

The repository uses the Aobus [formatting rules](.clang-format) and [STRICT checks](.clang-tidy). Both formatting targets enable `InsertBraces` on top of the checked-in style. Self-lint requires MIT license headers. Keep consumer settings in [example/.clang-tidy](example/.clang-tidy) and fixture options in `test/`.

## CI and compatibility

[GitHub Actions](https://github.com/czrocklee/aobus-tidy/actions/workflows/ci.yml) checks pull requests, pushes to `main` and manual runs. Linux also checks Python, shell, workflow and Bazel files. Both native jobs test the extracted source and the C++20 consumer. A failure on one platform does not cancel the other. The Linux job saves the source archive and checksum for inspection, not a plugin binary or a release.

When updating [the Nix pin](shell.nix), change the revision and its unpacked SHA-256 together. Verify the selected compiler, headers, formatter and clang-tidy host come from the intended toolchain. Include the results for each platform actually tested in the pull request. Call out any changes to check names, options, defaults, language requirements or diagnostic behavior.

## Publish a release

1. Choose the next [version](README.md#versioning-and-compatibility). Wait for both CI jobs to pass on the exact commit to release.
2. Tag that commit as `vX.Y.Z` and push the tag. Download GitHub's source tarball for the tag and run the [consumer smoke test](README.md#try-a-pinned-source-archive) with its SHA-256. Do not reuse the CI checksum. GitHub packages the tagged source tree under `aobus-tidy-X.Y.Z/`, whereas CI runs [script/package.sh](script/package.sh) to package only the files it lists under `aobus-tidy/`.
3. Publish a GitHub Release for that tag using GitHub's source archives. Note any new diagnostics, breaking changes and migration steps. Do not attach plugin binaries.
