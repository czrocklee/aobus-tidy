# Contributing to aobus-tidy

For a missed warning or a false positive, include a small compilable example, the check name and options, and the expected diagnostic or reason to stay silent. Include the language mode, OS, standard library and `clang-tidy --version`. If loading fails, include how you selected the LLVM and Clang SDKs. Remove private paths and unrelated project code.

## Change a check

Start with the [catalog](CHECKS.md) and [check design guide](doc/development/check-design.md). State which style or design the check prefers and identify the closest case where that preference does not apply. Reproduce a regression with the old plugin before changing the matcher.

For a new check, follow [naming and file ownership](doc/development/naming-convention.md), use `clang::tidy::aobus`, register the alias in [src/Module.cpp](src/Module.cpp) and add a [reference page](#document-the-check).

### Add a test

Start with `test/<feature>/<check-name>.cpp` or `.h`. Add a positive example and the closest case that must stay quiet. The [runner](script/verify.py) checks the file, line, check name and message. Missing, duplicate and unmarked warnings fail the test.

- Put `// warn: required message fragment` on the target line or immediately above it. Use one warning per line. Distinguish the intended advice from a wrong recommendation, such as `any_of` versus `none_of`. A final `$` matches the end of the message.
- Use `// warn at token: fragment` to require the column of the first `token` on the target line.
- Both macOS architectures use libc++; Windows uses the MSVC standard library. Guard expressions that only one library accepts. The runner reads warning markers even in inactive preprocessor branches.

When a check needs more inputs, move its single file to `test/<feature>/<check-name>/default.cpp` or `default.h`. [CTest](test/CMakeLists.txt) and [Bazel](test/fixtures.bzl) discover these sibling files:

| Input | Purpose |
| --- | --- |
| `custom.cpp` or `custom.h` | Override every option, one `// option: Key=Value` line per short key. Use `@FIXTURE_DIR@` for the file's directory. See [CTAD](test/initialization/aobus-modernize-use-ctad/custom.cpp). |
| `since-cxxNN.cpp` | Require warnings at C++NN and silence in the previous standard. Keep the triggering expression legal in both modes. |
| `cxxNN.cpp` | Run only in C++NN, for example `cxx03.cpp`. |
| `scenario.txt` | Set up multiple files, compiler flags, a different target or an invalid configuration. The [scenario format](script/scenario.py) supports `header-extensions:` for the global extension list, `system-headers: true` to include system diagnostics, `env:` to set or unset a variable for one case and `@NUL@` in an option value. |

Default and custom inputs run in C++23 unless the test selects another mode. Keep mode overrides, extra runs and scenario labels in sync in both test definitions. Declare any auxiliary headers and data files in `_fixture` so they reach the Bazel sandbox. Reuse an input with `--silent` to test a lower standard or `--silent-without OptionName` to remove one override and require silence. The registry test compares the custom keys with the plugin's option inventory. Implement `storeOptions`: the runner applies the configuration returned by `--dump-config`. Choose examples that would fail if the override were ignored.

If two checks disagree, add the spelling they should both accept to [test/strict.cpp](test/strict.cpp). The `strict-policy` test runs the same configuration as self-lint and fails on any warning. Keep the example that should warn in the individual check's fixture.

For a warning that depends on STRICT's configuration of an upstream check, add `test/strict/<check-name>.cpp`. Register it in the `--strict` loop in [fixtures.bzl](test/fixtures.bzl) and with `add_strict_fixture` in [CMakeLists.txt](test/CMakeLists.txt). The runner keeps the full policy but turns off warning promotion so it can match `// warn:` markers. See the [discarded lock cases](test/strict/bugprone-unused-return-value.cpp).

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

On Windows x64, run the [static host checks](doc/manual/getting-started.md#windows-x64). On Linux x86-64, enter `nix-shell --pure` at the repository root. On [macOS](doc/manual/getting-started.md#macos), run `source script/macos.sh` in Bash and add `"${macos_flags[@]}"` after `run` or `test`. Keep `--host_compilation_mode=fastbuild` in [the project configuration](.bazelrc). The fixtures and fuzzers load the execution-configured plugin, and optimization can hide crashes.

```sh
bazel run //plugin:format               # rewrites plugin and example C++ files
bazel test //test:aobus-modernize-use-starts-with/default-cxx20
bazel test --test_tag_filters=aobus-modernize-use-starts-with //test:fixtures
bazel test //test:registry //test:manual
bazel test //test:check
```

Editors can no longer discover the project style automatically because the repository has no local `.clang-format`. Use the [Bazel formatting targets](plugin/BUILD.bazel) for the [pinned toolchain](MODULE.bazel) style with `InsertBraces` enabled.

Use a CTest name after `//test:` for one case or the check name as a tag to include shared scenarios. The `dependent-code` test runs all checks over [templates that nothing instantiates](test/dependent/code.h) and fails if one of them crashes; add new kinds of expressions there. The [self-lint rule](lint/BUILD.bazel) analyzes each header as a main file with its sibling’s compile flags and no precompiled header. Give each new header a matching `.cpp`. Do not bulk-format fixtures: line breaks, macro spelling and comments can be part of the input.

After changing `use-ctad`, `local-initialization-style`, `braced-initialization` or `strict-forward-declaration`, also run the matching target of the [fuzzer](script/fuzz/fuzz.py): `ctad`, `local-style`, `braces` or `forward`. CI does not run it.

```sh
bazel run //script/fuzz:ctad
bazel run //script/fuzz:ctad -- --seed 9187 --batches 3
```

With `bazel run`, inspect failures in the directory printed by the fuzzer. With `bazel test`, the sandbox goes away; look in `bazel-testlogs/script/fuzz/<target>/test.outputs/` instead.

The fuzzer writes random programs, applies the advice they get and compiles them again. For `ctad`, the variable must keep its type. For `local-style` and `braces`, the same constructor must be selected, temporaries must end at the same time, and no member may become unset. For `forward`, the header must still compile, and Clang must generate the same LLVM IR for each function and variable that both versions define, including those of a second header and functions that return the layout of the class. Bazel supplies the same host, plugin and include paths as the fixtures. Each run prints its seed; pass it after `--` with `--seed` to repeat the run. Use `--plugin /absolute/path/to/library.so` to check a different build against that host. Add wrong advice to the fixture before fixing it. No findings only means that the [generators](script/fuzz/) did not write a failing program, so extend them with the constructs that a change handles. `--unreported 5` prints programs that the advice would also fit.

For changes to the SDK or consumer example, run the [Bazel and CMake checks](README.md#check-the-plugin-itself) against your working tree. The [Bazel consumer](example/MODULE.bazel) builds the plugin again in the execution configuration. When updating the toolchain, use the same tested `main` commit in both modules and the native CI checkout. Run `bazel mod graph --lockfile_mode=update` to refresh `MODULE.bazel.lock`, including extensions the native binary does not use.

Bazel self-lint (`//lint`) and the STRICT fixtures use `//lint:self_options`, which adds an MIT license requirement to the [shared options](options.bzl). `//test:lint-policy` checks that only self-lint rejects the MIT-0 fixture. Standalone CMake uses [.clang-tidy](.clang-tidy) as a reference. Its regexes also accept macros such as `DEBUGCHOICE` and headers such as `errnoXh`; the toolchain matches `DEBUG_` and `errno.h` more narrowly. Test policy changes with both builds. Keep the four-check consumer policy in [example/.clang-tidy](example/.clang-tidy) and fixture options in `test/`.

## CI and compatibility

[GitHub Actions](https://github.com/czrocklee/aobus-tidy/actions/workflows/ci.yml) checks pull requests, pushes to `main` and manual runs. Linux x86-64, macOS Intel and macOS ARM64 run `./script/check-bazel.sh` for the full Bazel suite and standalone example. Both macOS jobs use native LLVM 23.1.7 and Xcode for Bazel. Linux and macOS ARM64 also run `cmake --preset dev && cmake --build --preset check` and `./example/smoke.sh` with Nix LLVM 23.1.3.

Windows x64 uses [the static host driver](script/windows.py) with MSVC and LLVM 23.1.3. `//test:standalone` exports the same driver arguments as `//test:fixtures` and `//test:lint-policy` for execution outside Unix runfiles. In scenarios, prefix individual lines with `windows: ` or `posix: ` only when the filesystem requires different inputs or expectations. Keep each case active on both platforms.

Only Linux creates a temporary archive with `git archive HEAD`. CI tests both [archive consumers](README.md#try-a-pinned-source-archive) and uses `http_archive` to build the three source targets with `rules_cc` as the only dependency. Linux also compares the CTest, Bazel and standalone fixture lists and checks Python, shell, workflow and Bazel files.

When updating [the Nix pin](shell.nix), change the revision and its unpacked SHA-256 together. Verify the selected compiler, headers, formatter and clang-tidy host come from the intended toolchain. Include the results for each platform actually tested in the pull request. Call out any changes to check names, options, defaults, language requirements or diagnostic behavior.

## Publish a release

1. Choose the next [version](README.md#versioning-and-compatibility). Wait for all CI jobs to pass on the exact commit to release.
2. Tag that commit as `vX.Y.Z` and push the tag. Download GitHub's source tarball for the tag and run both [consumer tests](README.md#try-a-pinned-source-archive) with its SHA-256.
3. Publish a GitHub Release for that tag using GitHub's source archives. Note any new diagnostics, breaking changes and migration steps. Do not attach plugin binaries.
