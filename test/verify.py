# SPDX-License-Identifier: MIT

import json
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path


def run(*args: str) -> str:
    result = subprocess.run(
        [tidy, f"--load={plugin}", "--use-color=false", "--quiet", *args],
        check=False,
        text=True,
        capture_output=True,
        timeout=120,
    )
    if (
        result.returncode
        or "warning:" in result.stderr
        or "-load request ignored" in result.stderr
    ):
        sys.exit(
            f"clang-tidy exited with {result.returncode}\n{result.stdout}{result.stderr}"
        )
    return result.stdout


def fixture_names(directory: Path) -> list[str]:
    return sorted(
        p.stem
        for p in directory.glob("aobus-*")
        if p.suffix in {".cpp", ".h"} and p.is_file()
    )


def option_keys(dumped: str) -> set[str]:
    return set(re.findall(r"^\s*(aobus-[\w-]+\.\w+):", dumped, re.MULTILINE))


def verify_registry() -> None:
    root = Path(__file__).parent
    output = run("--config={}", "--checks=-*,aobus-*", "--list-checks")
    actual = sorted(re.findall(r"^\s*(aobus-\S+)$", output, re.MULTILINE))
    fixtures = fixture_names(root)
    if not actual or actual != fixtures:
        sys.exit(f"Registered: {actual}\nFixtures: {fixtures}")
    options = option_keys(run("--config={}", "--checks=-*,aobus-*", "--dump-config"))
    profiles = {p.stem: p for p in root.glob("aobus-*.json")}
    covered = {
        f"{alias}.{key}"
        for alias, profile in profiles.items()
        for key in json.loads(profile.read_text(encoding="utf-8"))
    }
    if options != covered:
        sys.exit(
            f"Uncovered: {sorted(options - covered)}\nUnknown: {sorted(covered - options)}"
        )
    configurable = sorted({key.split(".")[0] for key in options})
    defaults = fixture_names(root / "defaults")
    if configurable != sorted(profiles) or configurable != defaults:
        sys.exit(
            f"Configurable: {configurable}\nProfiles: {sorted(profiles)}\nDefaults: {defaults}"
        )
    for override in (root / "defaults").glob("aobus-*.json"):
        sys.exit(f"Default fixtures must not override options: {override}")


@dataclass(frozen=True)
class Marker:
    message: str
    column: int = 0

    def matches(self, message: str, column: int) -> bool:
        """The text is a fragment of the message. A final `$` matches the end."""
        if self.column and self.column != column:
            return False
        if self.message.endswith("$"):
            return message.endswith(self.message[:-1])
        return self.message in message


def expected_warnings(lines: list[str]) -> dict[int, Marker]:
    """Read `// warn: message` and `// warn at token: message` markers by line."""
    expected = {}
    for index, text in enumerate(lines):
        found = re.search(r"// warn(?: at (.+?))?: +(.*\S)", text)
        if found is None:
            if "// warn" in text:
                sys.exit(f"line {index + 1}: invalid warning marker")
            continue
        target = index if text[: found.start()].strip() else index + 1
        column = 0
        if found[1]:
            column = lines[target].find(found[1]) + 1
            if not column:
                sys.exit(f"line {target + 1}: no '{found[1]}' for the marker")
        if target + 1 in expected:
            sys.exit(f"line {index + 1}: second marker for one line")
        expected[target + 1] = Marker(found[2], column)
    return expected


def fixture_config(source: Path, omit: str) -> str:
    checks = f"-*,{source.stem}"
    profile = source.with_suffix(".json")
    if not profile.exists() and not omit:
        return json.dumps({"Checks": checks})

    values = json.loads(profile.read_text(encoding="utf-8"))
    if omit:
        del values[omit]
    options = {
        f"{source.stem}.{key}": value.replace("@FIXTURE_DIR@", source.parent.as_posix())
        for key, value in values.items()
    }
    config = json.dumps({"Checks": checks, "CheckOptions": options})
    run(f"--config={config}", "--verify-config")
    dumped = run(f"--config={config}", "--dump-config")
    missing = options.keys() - option_keys(dumped)
    if missing:
        sys.exit(f"Missing options in --dump-config: {sorted(missing)}")
    return dumped


def verify(
    source: Path, standard: str, *includes: str, silent: bool = False, omit: str = ""
) -> None:
    expected = expected_warnings(source.read_text(encoding="utf-8").splitlines())
    if not expected:
        sys.exit(f"{source}: no // warn: markers")
    if silent:
        expected.clear()
    output = run(
        f"--config={fixture_config(source, omit)}",
        "--header-filter=.*",
        str(source),
        "--",
        "-xc++",
        standard,
        f"-I{source.parent}",
        *(f"-isystem{path}" for path in includes),
    )
    print(output, end="")
    problems = []
    for diagnostic in output.splitlines():
        if "warning:" not in diagnostic or re.match(r"\s*\d+ \|", diagnostic):
            continue
        match = re.fullmatch(r"(.+):(\d+):(\d+): warning: (.*) \[([^]]+)\]", diagnostic)
        if not match:
            sys.exit(f"Unexpected diagnostic: {diagnostic}")
        path, lineno, column, message, alias = match.groups()
        required = expected.pop(int(lineno), None)
        if (
            Path(path) != source
            or alias != source.stem
            or not required
            or not required.matches(message, int(column))
        ):
            problems.append(f"Unexpected: {diagnostic}")
            problems += [f"  Expected: {required.message}"] if required else []
    problems += [
        f"Missing: {source}:{line}: {marker.message}"
        for line, marker in expected.items()
    ]
    if problems:
        sys.exit("\n".join(problems))


if __name__ == "__main__":
    tidy, plugin, fixture, *flags = sys.argv[1:]
    if fixture == "--registry":
        verify_registry()
    elif fixture == "--silent":
        verify(Path(flags[0]), *flags[1:], silent=True)
    elif fixture == "--silent-without":
        verify(Path(flags[1]), *flags[2:], silent=True, omit=flags[0])
    else:
        verify(Path(fixture), *flags)
