# Naming and file ownership

These conventions apply to the plugin and its development tools. They adapt the [Aobus naming guide](https://github.com/czrocklee/Aobus/blob/main/doc/development/naming-convention.md) and [checker development guide](https://github.com/czrocklee/Aobus/blob/main/doc/development/lint/checker-development.md). The [check catalog](../../CHECKS.md) describes the rules users can enable in their own projects.

## Names

- Use lowercase **singular** names for feature directories: `check/`, `algorithm/`, `test/`, `doc/`. Separate words with hyphens, as in `forward-declaration/`.
- Name C++ files after the type or operation they implement. A check uses `PascalCase` and ends in `Check`, as in `UseStartsWithCheck.h` and `UseStartsWithCheck.cpp`. Keep each plugin header beside its same-stem `.cpp`: [self-lint](../../plugin/BUILD.bazel) uses that source's compile command for the header.
- Choose a name that tells a caller what to expect. Prefer `IncludeGraph` or `LookupIndex` to `Common`, `Utils` or `Helpers`. Use a free function for a stateless operation rather than a class with only static methods.
- Use `PascalCase` for types and scoped enumerators, `camelCase` for functions, parameters, locals and public struct fields, `_camelCase` for private class fields, and `kCamelCase` for `constexpr` variables and global, static or class constants. Preserve spellings required by Clang callbacks.
- Use `snake_case` for Python modules and `kebab-case` for Markdown topic files and shell scripts.

## Where code belongs

Find the alias in [src/Module.cpp](../../src/Module.cpp), then follow the registered class to its header. Group by the code that checks share, not by the alias prefix. For example, `aobus-modernize-use-starts-with` belongs in [algorithm](../../src/check/algorithm/). Moving a check does not change its public alias or option keys.

Start with the narrowest owner:

1. **One check:** keep private functions in its `.cpp`. If the analysis needs its own files, keep them beside that check. For example, comparing two compilations to decide whether a forward declaration is safe belongs with the forward-declaration check.
2. **One family:** put checks and the operations they share in `src/check/<feature>/`. For example, recognizing a search compared with the end of the same range belongs with the algorithm checks.
3. **Several families:** move an operation to `src/analysis/` only when checks in different families need the same answer under the same conditions. For example, `SemaQuery` lets several families ask Clang to analyze an expression. Using Clang alone does not make code shared.

Checks own options, matchers and diagnostics. Shared analysis returns facts or an explicit unknown result. It does not depend on check classes or decide what advice to give. Register check aliases in `src/Module.cpp`.

## Where tests belong

Group cases by the behavior they exercise. Start with one input containing both a warning and the nearest example that should stay silent. Add a separate input when the cases need different compilation settings, options or files.

Mirror `src/check/<feature>/` under `test/<feature>/`. Use the full alias as the filename for a [single input](../../test/algorithm/aobus-modernize-use-starts-with.cpp) or as the directory name for [several inputs](../../test/initialization/aobus-modernize-use-ctad/). Keep private headers and configuration with their cases. Put files used by multiple families in [test/input/](../../test/input/).

Keep runners and generators in [script/](../../script/). Extend the shared runners rather than writing a Python script per check. See [Change a check](../../CONTRIBUTING.md#change-a-check) for input names, options and warning markers.
