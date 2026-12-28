# SPDX-License-Identifier: MIT

"""Check the four errors expected from the C++20 consumer's bad.cpp."""

import re
import sys
from pathlib import Path


def check_diagnostics(output: str) -> None:
    expected = {
        "aobus-implicit-bool-conversion-in-init": "explicit '!= 0'",
        "aobus-modernize-use-starts-with": "use starts_with()",
        "aobus-modernize-use-ranges-any-of": "use std::ranges::any_of",
        "aobus-readability-async-function-naming": "'fetchAsync' must end with 'Later'",
    }
    for line in output.splitlines():
        if re.match(r"\s*\d+ \|", line):
            continue
        if "clang-diagnostic-error" in line or line.count("error:") > 1:
            sys.exit(f"Unexpected compiler error: {line}")
        if "error:" not in line and ",-warnings-as-errors]" not in line:
            continue
        match = re.search(r": error: (.+) \[([^]]+),-warnings-as-errors\]", line)
        if not match or match[2] not in expected:
            sys.exit(f"Unexpected diagnostic: {line}")
        message, check = match.groups()
        fragment = expected.pop(check)
        if fragment not in message:
            sys.exit(f"Expected {check} to report: {fragment}")
    if expected:
        sys.exit(f"Missing diagnostics: {', '.join(expected)}")
    print("lint-good passed and lint-bad reported all four checks.")


if __name__ == "__main__":
    check_diagnostics(Path(sys.argv[1]).read_text(encoding="utf-8", errors="replace"))
