# SPDX-License-Identifier: MIT

import json
import os
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

# Resolving this symlink would read the checkout instead of the test's runfiles.
TEST = Path(__file__).absolute().parents[1] / "test"
WARNING = re.compile(r"(.+):(\d+):(\d+): warning: (.*) \[([^]]+)\]")


def host_command(tidy: str, plugin: str) -> list[str]:
    if plugin != "-":
        return [tidy, f"--load={plugin}"]
    if sys.platform == "win32":
        resources = Path(os.environ["WINDOWS_LLVM_SDK"]) / "lib/clang/23"
        return [
            tidy,
            f"--extra-arg-before=-resource-dir={resources}",
            "--extra-arg-before=-fno-delayed-template-parsing",
            "--extra-arg-before=-D_CRT_SECURE_NO_WARNINGS",
        ]
    return [tidy]


def run(*args: str, quiet: bool = True) -> str:
    options = ["--use-color=false", "--quiet"] if quiet else []
    result = subprocess.run(
        [*host, *options, *args],
        check=False,
        encoding="utf-8",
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


def lint_inputs(root: Path) -> set[Path]:
    return {p for p in (root / "src").rglob("*") if p.suffix in {".cpp", ".h"}}


def check_inputs() -> list[Path]:
    return sorted(
        path
        for path in TEST.glob("*/aobus-*")
        if path.is_dir() or path.suffix in {".cpp", ".h"}
    )


def verify_policy(command: list[str]) -> set[str]:
    subprocess.run([*command, "--verify-config"], check=True)
    enabled = subprocess.check_output([*command, "--list-checks"], text=True).split()
    if "readability-braces-around-statements" not in enabled:
        sys.exit("Expected readability-braces-around-statements to be enabled")
    checks = {name for name in enabled if name.startswith("aobus-")}
    expected = {path.stem for path in check_inputs()}
    if not checks or checks != expected:
        sys.exit(f"Unexpected Aobus checks: {sorted(checks ^ expected)}")
    config = subprocess.check_output([*command, "--dump-config"], text=True)
    if not re.search(r"^WarningsAsErrors:\s+'\*'$", config, re.MULTILINE):
        sys.exit("Expected all warnings to be treated as errors")
    return checks


def read_options(source: Path) -> dict[str, str]:
    options = {}
    for number, line in enumerate(source.read_text(encoding="utf-8").splitlines(), 1):
        if not line.startswith("// option:"):
            continue
        match = re.fullmatch(r"// option: (\w+)=(.*)", line)
        if not match or match[1] in options:
            sys.exit(f"{source}:{number}: invalid or duplicate option: {line}")
        options[match[1]] = match[2].replace("@FIXTURE_DIR@", source.parent.as_posix())
    if source.stem == "custom" and not options:
        sys.exit(f"{source}: missing // option: lines")
    if source.stem != "custom" and options:
        sys.exit(f"{source}: only custom.cpp or custom.h can override options")
    return options


def option_keys(dumped: str) -> set[str]:
    return set(re.findall(r"^\s*(aobus-[\w-]+\.\w+):", dumped, re.MULTILINE))


def verify_registry() -> None:
    output = run("--config={}", "--checks=-*,aobus-*", "--list-checks")
    actual = sorted(re.findall(r"^\s*(aobus-\S+)$", output, re.MULTILINE))
    inputs = check_inputs()
    fixtures = sorted(path.stem for path in inputs)
    if not actual or actual != fixtures:
        sys.exit(f"Registered: {actual}\nFixtures: {fixtures}")

    options = option_keys(run("--config={}", "--checks=-*,aobus-*", "--dump-config"))
    covered: set[str] = set()
    for path in inputs:
        if path.is_file():
            read_options(path)
            continue
        defaults = [
            p for p in (path / "default.cpp", path / "default.h") if p.is_file()
        ]
        if len(defaults) != 1:
            sys.exit(f"{path}: expected one default.cpp or default.h")
        read_options(defaults[0])
        for profile in path.glob("custom.*"):
            if profile.name not in {"custom.cpp", "custom.h"}:
                sys.exit(f"Unexpected profile: {profile}")
            covered.update(f"{path.name}.{key}" for key in read_options(profile))
    if options != covered:
        sys.exit(
            f"Uncovered: {sorted(options - covered)}\nUnknown: {sorted(covered - options)}"
        )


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
            # Clang counts UTF-8 bytes, not code points.
            code = text[: found.start()] if target == index else lines[target]
            column = code.encode("utf-8").find(found[1].encode("utf-8")) + 1
            if not column:
                sys.exit(f"line {target + 1}: no '{found[1]}' for the marker")
        if target + 1 in expected:
            sys.exit(f"line {index + 1}: second marker for one line")
        expected[target + 1] = Marker(found[2], column)
    return expected


def config_json(settings: dict[str, object]) -> str:
    # LLVM's YAML reader does not combine escaped UTF-16 surrogate pairs.
    return json.dumps(settings, ensure_ascii=False)


def fixture_config(source: Path, alias: str, omit: str) -> str:
    checks = f"-*,{alias}"
    values = read_options(source)
    if not values and not omit:
        return config_json({"Checks": checks})
    if omit:
        del values[omit]
    options = {f"{alias}.{key}": value for key, value in values.items()}
    config = config_json({"Checks": checks, "CheckOptions": options})
    run(f"--config={config}", "--verify-config")
    dumped = run(f"--config={config}", "--dump-config")
    missing = options.keys() - option_keys(dumped)
    if missing:
        sys.exit(f"Missing options in --dump-config: {sorted(missing)}")
    return dumped


def verify(
    source: Path,
    standard: str,
    *includes: str,
    silent: bool = False,
    omit: str = "",
    config_file: str = "",
) -> None:
    source = source.absolute()
    check = source.parent.name
    if not check.startswith("aobus-"):
        check = source.stem
    if config_file:
        config = (config_file, "--warnings-as-errors=-*")
    else:
        config = (
            f"--config={fixture_config(source, check, omit)}",
            "--header-filter=.*",
        )
    expected = expected_warnings(source.read_text(encoding="utf-8").splitlines())
    if not expected:
        sys.exit(f"{source}: no // warn: markers")
    if silent:
        expected.clear()
    output = run(
        *config,
        str(source),
        "--",
        "-xc++",
        standard,
        f"-I{source.parent}",
        f"-I{TEST}",
        *(f"-isystem{path}" for path in includes),
    )
    print(output, end="")
    problems = []
    for diagnostic in output.splitlines():
        if "warning:" not in diagnostic or re.match(r"\s*\d+ \|", diagnostic):
            continue
        match = WARNING.fullmatch(diagnostic)
        if not match:
            sys.exit(f"Unexpected diagnostic: {diagnostic}")
        path, lineno, column, message, alias = match.groups()
        required = expected.pop(int(lineno), None)
        if (
            Path(path) != source
            or alias != check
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
    host = host_command(tidy, plugin)
    if fixture == "--registry":
        verify_registry()
    elif fixture == "--lint-policy":
        if len(flags) != 2 or not all(
            arg.startswith("--config-file=") for arg in flags
        ):
            sys.exit("--lint-policy requires public and self-lint --config-file=PATH")
        public, strict = flags
        for policy in (public, strict):
            verify_policy([*host, policy])
        license_case = TEST / "header/aobus-license-header/custom.cpp"
        verify(license_case, "-std=c++23", config_file=public, silent=True)
        verify(license_case, "-std=c++23", config_file=strict)
    elif fixture == "--strict-policy":
        run(*flags, quiet=False)
    elif fixture == "--dependent":
        output = run(*flags)
        advice = "replace this include with forward declaration: struct Complete;"
        if f"warning: {advice} [aobus-strict-forward-declaration]" not in output:
            sys.exit(f"Missing forward declaration advice for 'Complete':\n{output}")
    elif fixture == "--strict":
        if len(flags) < 2 or not flags[0].startswith("--config-file="):
            sys.exit("--strict requires --config-file=PATH and a source file")
        verify(Path(flags[1]), *flags[2:], config_file=flags[0])
    elif fixture == "--silent":
        verify(Path(flags[0]), *flags[1:], silent=True)
    elif fixture == "--silent-without":
        verify(Path(flags[1]), *flags[2:], silent=True, omit=flags[0])
    else:
        verify(Path(fixture), *flags)
