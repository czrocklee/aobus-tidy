# SPDX-License-Identifier: MIT

import argparse
import json
import shlex
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def without_pch(command: str) -> list[str]:
    args = shlex.split(command)
    # CMake can force both the compiled PCH and its textual wrapper. Neither
    # may supply missing declarations when a header is checked on its own.
    result: list[str] = []
    for arg in args:
        if Path(arg).name in {"cmake_pch.hxx.pch", "cmake_pch.hxx"}:
            if result[-3:] in (
                ["-Xclang", "-include-pch", "-Xclang"],
                ["-Xclang", "-include", "-Xclang"],
            ):
                del result[-3:]
            elif result[-1:] in (["-include"], ["-include-pch"]):
                result.pop()
            else:
                sys.exit(f"Unrecognized CMake PCH flags in {command}")
        else:
            result.append(arg)
    return result


def database(build: Path, files: list[Path]) -> list[dict[str, object]]:
    rows = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    commands = {Path(row["file"]).resolve(): row for row in rows}
    entries = []
    for path in files:
        owner = path.with_suffix(".cpp")
        if owner not in commands:
            sys.exit(f"Missing compile command for {path} (expected {owner})")
        row = commands[owner]
        args = without_pch(row["command"])
        if path != owner:
            index = args.index(row["file"])
            args[index : index + 1] = ["-x", "c++-header", str(path)]
        entries.append(
            {"directory": row["directory"], "file": str(path), "arguments": args}
        )
    return entries


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Lint the built plugin's sources and standalone headers"
    )
    parser.add_argument(
        "-p", type=Path, default=ROOT / "build/dev", help="CMake build directory"
    )
    parser.add_argument("-j", type=int, default=4, help="parallel clang-tidy processes")
    parser.add_argument("files", nargs="*", type=Path)
    options = parser.parse_args()
    if options.j < 1:
        parser.error("-j must be positive")
    inventory = {p for p in (ROOT / "src").rglob("*") if p.suffix in {".cpp", ".h"}}
    selected = {p.resolve() for p in options.files} or inventory
    if selected - inventory:
        parser.error(f"Not a plugin source or header: {min(selected - inventory)}")
    files = sorted(selected)
    tools = options.p / "lint-tools.txt"
    if not tools.is_file():
        parser.error(
            f"Configure a standalone Ninja or Unix Makefiles build with tests enabled: {options.p}"
        )
    tidy, plugin, *includes = tools.read_text(encoding="utf-8").splitlines()
    command = [
        tidy,
        f"--load={plugin}",
        f"--config-file={ROOT / '.clang-tidy'}",
        "--use-color=false",
    ]
    subprocess.run([*command, "--verify-config"], check=True)
    enabled = subprocess.check_output([*command, "--list-checks"], text=True).split()
    if "readability-braces-around-statements" not in enabled:
        sys.exit("Self-lint must enforce readability-braces-around-statements")
    checks = {name for name in enabled if name.startswith("aobus-")}
    expected = {
        p.stem for p in (ROOT / "test").glob("aobus-*") if p.suffix in {".cpp", ".h"}
    }
    if not checks or checks != expected:
        sys.exit(f"Unexpected self-lint checks: {sorted(checks ^ expected)}")

    with tempfile.TemporaryDirectory() as directory:
        db = database(options.p, files)
        (Path(directory) / "compile_commands.json").write_text(
            json.dumps(db), encoding="utf-8"
        )
        command.extend(["-p", directory, "--quiet", "--warnings-as-errors=*"])
        command.extend(f"--extra-arg=-isystem{d}" for d in includes if d)

        def run(path: Path) -> int:
            result = subprocess.run(
                [*command, str(path)], check=False, capture_output=True, text=True
            )
            if result.stdout or result.stderr:
                print(result.stdout + result.stderr, end="", flush=True)
            return result.returncode

        with ThreadPoolExecutor(max_workers=options.j) as workers:
            failed = sum(status != 0 for status in workers.map(run, files))
    print(f"Self-lint: {len(files)} files, {len(checks)} aobus checks, {failed} failed")
    return int(failed != 0)


if __name__ == "__main__":
    sys.exit(main())
