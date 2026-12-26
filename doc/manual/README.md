# Aobus user manual

Aobus is an opinionated modern C++ linter for clang-tidy. Choose the conventions you want to adopt. Aobus explains where they apply and leaves edits to you.

**Looking up a warning?** Copy the `aobus-…` name in brackets and find it in the [check catalog](../../CHECKS.md). **Changing a setting?** Start with the [option index](checks/README.md).

| I want to… | Start here |
| --- | --- |
| Decide whether Aobus fits my project | [What Aobus recommends](introduction.md) |
| Build the plugin and reproduce a warning | [Getting started](getting-started.md) |
| Choose checks and set their arguments | [Configuration](configuration.md) |
| Understand the conventions behind the checks | [The Aobus style](style-guide.md) |
| Run clang-tidy on my sources, headers or CI builders | [Command line, CMake and Bazel](integration.md) |
| Decide whether to follow or suppress a suggestion | [Reading diagnostics](diagnostics.md) |
| Roll out checks without adopting the entire policy | [Adopting Aobus](adoption.md) |
| Diagnose a loading error, missing warning or duplicate suggestion | [Troubleshooting](troubleshooting.md) |

[Project overview](../../README.md) · [Reporting a problem or contributing](../../CONTRIBUTING.md)
