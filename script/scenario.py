# SPDX-License-Identifier: MIT

"""Run multi-file cases that a single fixture cannot express.

Each `=== name` case lists settings, then `--- path` files. `// warn:` markers
work as in verify.py, in every file, and headers are reported too. `forward:`
replaces the include of x.h in the main file, applying the advice of
aobus-strict-forward-declaration, and `after:` states whether the result `compiles`
or `breaks`. With `after: changes <condition>`, it compiles, but the constant
expression is no longer true. `invalid:` expects one message about the configuration, given as its
level and a fragment of its text. Only an `error: ` makes clang-tidy fail. The
markers apply in either case. `unterminated:` names a file without a final newline,
and `newline: cr` ends the lines of every file as in classic Mac OS. `first:` expects
a message at the first line of the main file, which a marker would change. `@DIR@`
stands for the directory of the case in flags, options, files, environment values
and `invalid:` messages.
Prefix individual lines with `windows: ` or `posix: ` when the filesystem interprets
paths differently. `@DRIVE@` in an environment value is the temporary drive, e.g. C:.
`env: NAME=value` sets a variable for clang-tidy; `env: NAME` unsets it.
`header-extensions:` sets clang-tidy's global HeaderFileExtensions with a JSON array.
`system-headers: true` passes `--system-headers` to the host.
`vfsoverlay:` names a case file to pass to clang-tidy as a virtual filesystem.
`@NUL@` in an option value becomes a NUL character after `@DIR@` substitution.
`checks:` overrides the check named by the parent directory and is required in
c-input.txt. The markers then see each message with its check name, as in
`message [aobus-license-header]`.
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

# Bazel's isolated Python omits the script directory from the import path.
sys.path.insert(0, str(Path(__file__).absolute().parent))
from verify import WARNING, Marker, config_json, expected_warnings, host_command

SETTINGS = {
    "flags",
    "main",
    "std",
    "link",
    "option",
    "env",
    "forward",
    "after",
    "unterminated",
    "newline",
    "invalid",
    "checks",
    "header-extensions",
    "system-headers",
    "vfsoverlay",
    "first",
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
            continue
        if cases and line.startswith(("windows: ", "posix: ")):
            platform, _, line = line.partition(": ")
            if (platform == "windows") != (os.name == "nt"):
                continue
        if line.startswith("--- ") and cases:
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
    if source.name == "c-input.txt":
        for case in cases:
            if not case.get("checks"):
                sys.exit(f"{source}:{case.line}: expected 'checks:'")
    return cases


def write(case: Case, root: Path) -> Path:
    for name, lines in case.files.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        newline = "\r" if case.get("newline") == "cr" else "\n"
        end = "" if name in case.settings.get("unterminated", []) else newline
        text = newline.join(lines) + end
        # Path.write_text() can keep the line endings only since Python 3.10.
        path.write_bytes(text.replace("@DIR@", root.as_posix()).encode("utf-8"))
    for link in case.settings.get("link", []):
        name, _, value = link.partition(" -> ")
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        # Windows preserves '/' in relative symlink targets, breaking traversal.
        target = Path(value)
        path.symlink_to(target, target_is_directory=(path.parent / target).is_dir())
        if not path.exists():
            sys.exit(f"{case.name}: broken link: {path} -> {target}")
    main = case.get("main", "main.h" if "main.h" in case.files else "main.cpp")
    return root / main


def tidy_run(
    case: Case, root: Path, main: Path, checks: str, options: dict[str, str]
) -> tuple[int, str]:
    settings: dict[str, object] = {"Checks": checks, "CheckOptions": options}
    if "header-extensions" in case.settings:
        settings["HeaderFileExtensions"] = json.loads(case.get("header-extensions"))
    config = config_json(settings)
    command = host.copy()
    if overlay := case.get("vfsoverlay"):
        command.append(f"--vfsoverlay={root / overlay}")
    command += [
        "--use-color=false",
        "--quiet",
        f"--config={config}",
        "--header-filter=.*",
        *(["--system-headers"] if case.get("system-headers") == "true" else []),
        str(main),
        "--",
        "-xc++",
        f"-std=c++{case.get('std', '23')}",
        *(f"-isystem{path}" for path in includes),
        *(
            flag.replace("@DIR@", root.as_posix())
            for flag in shlex.split(case.get("flags"))
        ),
    ]
    env = os.environ.copy()
    for entry in case.settings.get("env", []):
        name, separator, value = entry.partition("=")
        if separator:
            env[name] = value.replace("@DIR@", root.as_posix()).replace(
                "@DRIVE@", root.drive
            )
        else:
            env.pop(name, None)
    result = subprocess.run(
        command,
        check=False,
        encoding="utf-8",
        capture_output=True,
        timeout=120,
        env=env,
    )
    return result.returncode, result.stdout + result.stderr


def case_markers(case: Case, root: Path, main: Path) -> dict[tuple[Path, int], Marker]:
    first = case.get("first")
    return ({(main, 1): Marker(first)} if first else {}) | {
        ((root / name).resolve(), line): marker
        for name, lines in case.files.items()
        for line, marker in expected_warnings(lines).items()
    }


def check(case: Case) -> list[str]:
    # The space shows which part of a check or of this script splits paths.
    with tempfile.TemporaryDirectory(prefix="aobus tidy ") as directory:
        root = Path(directory).resolve()
        main = write(case, root)
        options = {}
        for option in case.settings.get("option", []):
            key, _, value = option.partition("=")
            options[f"{alias}.{key}"] = value.replace("@DIR@", root.as_posix()).replace(
                "@NUL@", "\0"
            )
        checks = case.get("checks")
        code, output = tidy_run(case, root, main, f"-*,{checks or alias}", options)
        lines = output.splitlines()
        problems = []
        if invalid := case.get("invalid").replace("@DIR@", root.as_posix()):
            found = [line for line in lines if "[clang-tidy-config]" in line]
            lines = [line for line in lines if line not in found]
            level, _, text = invalid.partition(": ")
            if (
                len(found) != 1
                or not found[0].startswith(f"{level}: ")
                or text not in found[0]
                or code != (1 if level == "error" else 0)
            ):
                problems.append(
                    f"expected one configuration message '{invalid}':\n{output}"
                )
        elif code:
            problems.append(f"did not compile:\n{output}")
        markers = case_markers(case, root, main)
        for line in lines:
            match = WARNING.fullmatch(line)
            if match is None:
                # Below a message, clang-tidy repeats the source line after its number.
                if re.search(r"\b(warning|error): ", line) and not re.match(
                    r"\s*\d+ \|", line
                ):
                    problems.append(f"unexpected: {line}")
                continue
            path = Path(match[1]).resolve()
            marker = markers.pop((path, int(match[2])), None)
            message = f"{match[4]} [{match[5]}]" if checks else match[4]
            if (
                marker is None
                or not marker.matches(message, int(match[3]))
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
    outcome, _, condition = case.get("after").partition(" ")
    if outcome not in {"compiles", "breaks", "changes"} or (
        bool(condition) != (outcome == "changes")
    ):
        return ["'forward' needs 'after: compiles', 'breaks' or 'changes <condition>'"]

    def compile_with(replacement: str, assertion: str = "") -> tuple[int, str]:
        source = text.replace(include, replacement)
        if assertion:
            source += f"\nstatic_assert({assertion});\n"
        main.write_text(source, encoding="utf-8")
        # Any registered check will do: clang-tidy reports compiler errors regardless.
        return tidy_run(case, root, main, "-*,aobus-license-header", {})

    def compiler_errors(code: int, output: str) -> bool:
        if code != 1:
            return False
        found = False
        for line in output.splitlines():
            if "error: " not in line or re.match(r"\s*\d+ \|", line):
                continue
            # A diagnostic quoting a lambda can span several lines.
            if not re.match(r".+:\d+:\d+: error: .+", line):
                return False
            found = True
        return found

    forward = case.get("forward") + "\n"
    # Next to the definition, a declaration of another class makes the name ambiguous.
    code, output = compile_with(forward + include)
    if code:
        return [f"'forward' does not declare the class of x.h:\n{output}"]
    code, output = compile_with(forward)
    if outcome == "breaks":
        if not compiler_errors(code, output):
            return [f"expected a compiler error, got exit {code}:\n{output}"]
        return []
    if code:
        return [f"the forward declaration failed with exit {code}:\n{output}"]
    if outcome != "changes":
        return []
    code, output = compile_with(include, condition)
    if code:
        return [f"the condition is not true with x.h:\n{output}"]
    # A failed assertion might be inside a template. Require success without overloading `!`.
    code, output = compile_with(forward, f"({condition}) ? false : true")
    if code:
        return [f"expected a false condition with the forward declaration:\n{output}"]
    return []


tidy, plugin, cases_file, *includes = sys.argv[1:]
host = host_command(tidy, plugin)
alias = Path(cases_file).parent.name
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
