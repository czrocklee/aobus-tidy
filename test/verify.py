# SPDX-License-Identifier: MIT

import json
import re
import subprocess
import sys
from pathlib import Path


def run(*args: str) -> str:
    result = subprocess.run(
        [tidy, f"--load={plugin}", "--use-color=false", "--quiet", *args],
        check=False,
        text=True,
        capture_output=True,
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


def expected_warnings(source: Path) -> dict[int, str]:
    expected = {}
    for line, text in enumerate(source.read_text(encoding="utf-8").splitlines(), 1):
        before, marker, message = text.partition("// warn: ")
        if marker:
            number = line if before.strip() else line + 1
            if not message.strip() or number in expected:
                sys.exit(f"{source}:{line}: invalid warning marker")
            expected[number] = message.strip()
    if not expected:
        sys.exit(f"{source}: no // warn: markers")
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
    expected = expected_warnings(source)
    if silent:
        expected.clear()
    output = run(
        f"--config={fixture_config(source, omit)}",
        str(source),
        "--",
        "-xc++",
        standard,
        f"-I{source.parent}",
        *(f"-isystem{path}" for path in includes),
    )
    print(output, end="")
    for diagnostic in output.splitlines():
        if "warning:" not in diagnostic:
            continue
        match = re.fullmatch(r"(.+):(\d+):\d+: warning: (.*) \[([^]]+)\]", diagnostic)
        if not match:
            sys.exit(f"Unexpected diagnostic: {diagnostic}")
        path, lineno, message, alias = match.groups()
        required = expected.pop(int(lineno), None)
        if (
            Path(path) != source
            or alias != source.stem
            or not required
            or required not in message
        ):
            sys.exit(f"Unexpected diagnostic: {diagnostic}\nExpected: {required}")
    if expected:
        sys.exit(f"Missing {source.stem} diagnostics: {expected}")


tidy, plugin, fixture, *flags = sys.argv[1:]
if fixture == "--registry":
    verify_registry()
elif fixture == "--silent":
    verify(Path(flags[0]), *flags[1:], silent=True)
elif fixture == "--silent-without":
    verify(Path(flags[1]), *flags[2:], silent=True, omit=flags[0])
else:
    verify(Path(fixture), *flags)
