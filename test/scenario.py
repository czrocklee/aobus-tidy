# SPDX-License-Identifier: MIT

"""Run multi-file cases that a single fixture cannot express.

Each `=== name` case lists settings, then `--- path` files. `// warn:` markers
work as in verify.py, in every file, and headers are reported too. `forward:`
replaces the include of x.h in the main file, applying the advice of
aobus-strict-forward-declaration, and `after:` states whether the result still
compiles. `invalid:` expects one message about the configuration, given as its
level and a fragment of its text. Only an `error: ` makes clang-tidy fail. The
markers apply in either case. `unterminated:` names a file without a final newline,
and `newline: cr` ends the lines of every file as in classic Mac OS. `@DIR@` stands
for the directory of the case in flags, options and files.
`checks:` runs other checks than the one that names the file. The markers then
see each message with its check name, as in `message [aobus-license-header]`.
"""

import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field
from pathlib import Path

from verify import Marker, expected_warnings

SETTINGS = {
    "flags",
    "main",
    "std",
    "link",
    "option",
    "forward",
    "after",
    "unterminated",
    "newline",
    "invalid",
    "checks",
}


@dataclass
class Case:
    name: str
    line: int
    settings: dict[str, list[str]] = field(default_factory=dict)
    files: dict[str, list[str]] = field(default_factory=dict)

    def get(self, key: str, default: str = "") -> str:
        return self.settings.get(key, [default])[-1]


def parse(source: Path) -> list[Case]:
    cases: list[Case] = []
    current: list[str] | None = None
    for number, line in enumerate(source.read_text(encoding="utf-8").splitlines(), 1):
        if line.startswith("=== "):
            cases.append(Case(line[4:].strip(), number))
            current = None
        elif line.startswith("--- ") and cases:
            current = cases[-1].files.setdefault(line[4:].strip(), [])
        elif current is not None:
            current.append(line)
        elif line.strip() and not line.startswith("#"):
            key, separator, value = line.partition(":")
            if not cases or not separator or key not in SETTINGS:
                sys.exit(f"{source}:{number}: unexpected line: {line}")
            cases[-1].settings.setdefault(key, []).append(value.strip())
    if not cases or len({case.name for case in cases}) != len(cases):
        sys.exit(f"{source}: expected uniquely named cases")
    return cases


def write(case: Case, root: Path) -> Path:
    for name, lines in case.files.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        newline = "\r" if case.get("newline") == "cr" else "\n"
        end = "" if name in case.settings.get("unterminated", []) else newline
        text = newline.join(lines) + end
        path.write_text(
            text.replace("@DIR@", root.as_posix()), encoding="utf-8", newline=""
        )
    for link in case.settings.get("link", []):
        name, _, target = link.partition(" -> ")
        (root / name).parent.mkdir(parents=True, exist_ok=True)
        (root / name).symlink_to(target)
    main = case.get("main", "main.h" if "main.h" in case.files else "main.cpp")
    return root / main


def tidy_run(
    case: Case, root: Path, main: Path, checks: str, options: dict[str, str]
) -> tuple[int, str]:
    config = json.dumps({"Checks": checks, "CheckOptions": options})
    command = [
        tidy,
        f"--load={plugin}",
        "--use-color=false",
        "--quiet",
        f"--config={config}",
        "--header-filter=.*",
        str(main),
        "--",
        "-xc++",
        f"-std=c++{case.get('std', '23')}",
        *(f"-isystem{path}" for path in includes),
        *shlex.split(case.get("flags").replace("@DIR@", root.as_posix())),
    ]
    result = subprocess.run(
        command, check=False, text=True, capture_output=True, timeout=120
    )
    return result.returncode, result.stdout + result.stderr


def case_markers(case: Case, root: Path) -> dict[tuple[Path, int], Marker]:
    return {
        ((root / name).resolve(), line): marker
        for name, lines in case.files.items()
        for line, marker in expected_warnings(lines).items()
    }


def check(case: Case) -> list[str]:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory).resolve()
        main = write(case, root)
        options = {}
        for option in case.settings.get("option", []):
            key, _, value = option.partition("=")
            options[f"{alias}.{key}"] = value.replace("@DIR@", root.as_posix())
        checks = case.get("checks")
        code, output = tidy_run(case, root, main, f"-*,{checks or alias}", options)
        lines = output.splitlines()
        problems = []
        if invalid := case.get("invalid"):
            found = [line for line in lines if "[clang-tidy-config]" in line]
            lines = [line for line in lines if line not in found]
            level, _, text = invalid.partition(": ")
            if (
                len(found) != 1
                or not found[0].startswith(f"{level}: ")
                or text not in found[0]
                or bool(code) != (level == "error")
            ):
                problems.append(
                    f"expected one configuration message '{invalid}':\n{output}"
                )
        elif code:
            problems.append(f"did not compile:\n{output}")
        markers = case_markers(case, root)
        for line in lines:
            match = re.fullmatch(
                r"(?:(.+):(\d+):(\d+): )?warning: (.*) \[([^]]+)\]", line
            )
            if match is None:
                continue
            path = Path(match[1]).resolve() if match[1] else root
            marker = markers.pop((path, int(match[2] or 0)), None)
            message = f"{match[4]} [{match[5]}]" if checks else match[4]
            if (
                marker is None
                or not marker.matches(message, int(match[3] or 0))
                or not (checks or match[5] == alias)
            ):
                problems.append(f"unexpected: {line.replace(str(root) + '/', '')}")
                problems += [f"  expected: {marker.message}"] if marker else []
        problems += [
            f"missing: {path.name}:{number}: {marker.message}"
            for (path, number), marker in markers.items()
        ]
        if case.get("forward"):
            problems += check_forward(case, root, main)
        return problems


def check_forward(case: Case, root: Path, main: Path) -> list[str]:
    """Apply the advice, then require the outcome that justifies the expectation."""
    text = main.read_text(encoding="utf-8")
    include = '#include "x.h"\n'
    if text.count(include) != 1:
        return [f"'forward' needs exactly one {include.strip()}"]
    if case.get("after") not in {"compiles", "breaks"}:
        return ["'forward' needs 'after: compiles' or 'after: breaks'"]

    def compile_with(replacement: str) -> tuple[bool, str]:
        main.write_text(text.replace(include, replacement), encoding="utf-8")
        # Any registered check will do: clang-tidy reports compiler errors regardless.
        code, output = tidy_run(case, root, main, "-*,aobus-license-header", {})
        return code == 0, output

    forward = case.get("forward") + "\n"
    # Next to the definition, a declaration of another class makes the name ambiguous.
    is_same_class, output = compile_with(forward + include)
    if not is_same_class:
        return [f"'forward' does not declare the class of x.h:\n{output}"]
    compiles, output = compile_with(forward)
    if compiles == (case.get("after") == "compiles"):
        return []
    return [
        f"the forward declaration {'compiles' if compiles else 'breaks'}:\n{output}"
    ]


tidy, plugin, cases_file, *includes = sys.argv[1:]
alias = Path(cases_file).stem
all_cases = parse(Path(cases_file))
with ThreadPoolExecutor(max_workers=min(8, os.cpu_count() or 1)) as pool:
    failures = 0
    for item, issues in zip(all_cases, pool.map(check, all_cases)):
        if issues:
            failures += 1
            print(f"FAIL {item.name} ({cases_file}:{item.line})")
            print("\n".join(f"  {issue}" for issue in issues))
print(f"{len(all_cases) - failures} of {len(all_cases)} cases passed")
sys.exit(1 if failures else 0)
