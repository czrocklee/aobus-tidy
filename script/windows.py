# SPDX-License-Identifier: MIT

"""Exercise the Windows static host built by a standalone Bazel consumer."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_diagnostics import check_diagnostics
from verify import host_command, lint_inputs

ROOT = Path(__file__).resolve().parents[1]


def fixtures(host: Path) -> bool:
    plan = ROOT / "bazel-bin/test/standalone.json"
    commands: dict[str, list[str]] = json.loads(plan.read_bytes())
    if not {"registry", "manual", "lint-policy"} <= commands.keys():
        sys.exit(f"Incomplete fixture list: {plan}")
    failures = []
    for name, (script, *args) in commands.items():
        print(f"Testing {name}", flush=True)
        result = subprocess.run(
            [sys.executable, "-I", "-B", "-X", "utf8", script, host, "-", *args],
            cwd=ROOT,
            check=False,
        )
        if result.returncode:
            failures.append(f"{name} (exit {result.returncode})")
    if failures:
        print(
            f"{len(failures)} of {len(commands)} fixture and policy tests failed:",
            *failures,
            sep="\n",
            file=sys.stderr,
        )
        return False
    print(f"Passed {len(commands)} fixture and policy tests", flush=True)
    return True


def self_lint(tidy: list[str], sdk: Path) -> None:
    command = [*tidy, "--config-file=bazel-bin/lint/self_options.json", "--quiet"]
    flags = [
        "-std=c++26",
        "-fno-rtti",
        "-fno-exceptions",
        "-DNDEBUG",
        "-D_MT",
        "-D_HAS_EXCEPTIONS=0",
        "-DCLANG_BUILD_STATIC",
        "-DLLVM_BUILD_STATIC",
        "-DNOMINMAX",
        "-D_WIN32_WINNT=0x0A00",
        "-Isrc",
        f"-isystem{sdk / 'include'}",
    ]

    def check(path: Path) -> None:
        mode = "c++-header" if path.suffix == ".h" else "c++"
        subprocess.run([*command, path, "--", "-x", mode, *flags], cwd=ROOT, check=True)

    files = sorted(lint_inputs(ROOT))
    if not files:
        sys.exit("No sources or headers found for self-lint")
    with ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(check, files))
    print(f"Self-lint passed for {len(files)} files", flush=True)


def consumer(root: Path, tidy: list[str], options: Path) -> None:
    flags = ["--", "-std=c++20", "-DCONSUMER_FLAG=1"]
    example = [*tidy, "--config-file=.clang-tidy"]
    for command in ([*tidy, f"--config-file={options}"], example):
        subprocess.run([*command, "--verify-config"], cwd=root, check=True)
        subprocess.run([*command, "good.cpp", *flags], cwd=root, check=True)
    bad = subprocess.run(
        [*example, "bad.cpp", *flags],
        cwd=root,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        encoding="utf-8",
        check=False,
    )
    print(bad.stdout, end="", flush=True)
    if bad.returncode != 1:
        sys.exit(f"Expected bad.cpp to exit with status 1, got {bad.returncode}")
    check_diagnostics(bad.stdout)


def exercise(tools: Path, work: Path) -> None:
    sdk = tools / "llvm"
    os.environ["WINDOWS_LLVM_SDK"] = str(sdk)
    bazel = [str(tools / "bazel.exe"), "--batch"]
    flags = ["--enable_runfiles=no", "--repo_env=USE_CLANG_CL=0"]
    missing = f"--repo_env=WINDOWS_LLVM_SDK={work / 'missing'}"
    subprocess.run(
        [*bazel, "build", *flags, missing, "//...", "//test:standalone"],
        cwd=ROOT,
        check=True,
    )
    root = work / "consumer"
    root.mkdir()
    for name in [".bazelrc", ".bazelversion", "MODULE.bazel.lock"]:
        shutil.copy(ROOT / name, root)
    for name in ["MODULE.bazel", "BUILD.bazel", ".clang-tidy", "good.cpp", "bad.cpp"]:
        shutil.copy(ROOT / "example" / name, root)
    bazel.append(f"--output_base={(work / 'base').as_posix()}")
    flags.append(f"--override_module=aobus_tidy={ROOT.as_posix()}")
    exports = [
        f"@aobus_tidy//:{name}" for name in ("module", "sources", "headers", "options")
    ]
    subprocess.run(
        [*bazel, "build", *flags, missing, "//...", *exports], cwd=root, check=True
    )
    flags += [
        "--repo_env=WINDOWS_LLVM_SDK",
        f"--repo_env=LLVM_COMPRESSION_LIBS={tools / 'compression'}",
        # Match LLVM's MSVC stack reserve for recursive parsing.
        "--linkopt=/STACK:10000000",
    ]
    targets = ["@aobus_tidy//:host", "@aobus_tidy//:options"]
    subprocess.run(
        [*bazel, "build", "--keep_going", *flags, *targets], cwd=root, check=True
    )
    files = subprocess.check_output(
        [*bazel, "cquery", *flags, "--output=files", f"set({' '.join(targets)})"],
        cwd=root,
        text=True,
    ).splitlines()
    (host,) = [root / path for path in files if Path(path).name == "aobus-tidy.exe"]
    (options,) = [root / path for path in files if Path(path).name == "options.json"]
    if options.read_bytes() != (ROOT / "bazel-bin/lint/options.json").read_bytes():
        sys.exit("The consumer and checkout produced different options")
    tidy = [*host_command(str(host), "-"), "--use-color=false"]
    consumer(root, tidy, options)
    fixtures_passed = fixtures(host)
    self_lint(tidy, sdk)
    if not fixtures_passed:
        sys.exit(1)


if __name__ == "__main__":
    if sys.platform != "win32" or len(sys.argv) != 2:
        sys.exit("Run on Windows x64: python -B script/windows.py TOOLS_DIR")
    with tempfile.TemporaryDirectory() as directory:
        exercise(Path(sys.argv[1]).resolve(), Path(directory))
