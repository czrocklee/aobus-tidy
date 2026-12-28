# SPDX-License-Identifier: MIT

"""Check the user manual against the loaded plugin, not a second option inventory."""

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from urllib.parse import unquote, urlsplit

sys.path.insert(0, str(Path(__file__).absolute().parent))
from verify import host_command

ROOT = Path(__file__).absolute().parents[1]
CHECKS = ROOT / "doc/manual/checks"


def run(*args: str) -> str:
    result = subprocess.run(
        [*host, "--quiet", *args],
        cwd=ROOT,
        env={**os.environ, "PROJECT_ROOT": str(ROOT)},
        check=False,
        capture_output=True,
        encoding="utf-8",
        timeout=120,
    )
    if result.returncode or "-load request ignored" in result.stderr:
        sys.exit(f"clang-tidy {' '.join(args)}\n{result.stdout}{result.stderr}")
    return result.stdout


def aliases(config: str) -> list[str]:
    return sorted(
        re.findall(r"^ +(aobus-\S+)$", run(config, "--list-checks"), re.MULTILINE)
    )


def dump_options(config: str) -> dict[str, str]:
    options = {}
    for line in run(config, "--dump-config").splitlines():
        if line.startswith("  aobus-"):
            key, value = line.strip().split(": ", 1)
            # LLVM quotes some scalars, including numbers and semicolon lists.
            if value.startswith("'") and value.endswith("'"):
                value = value[1:-1].replace("''", "'")
            options[key] = value or "''"
    return options


def check_option_index(options: dict[str, str]) -> None:
    path = CHECKS / "README.md"
    listed: list[str] = []
    for line in path.read_text(encoding="utf-8").splitlines():
        row = re.search(r"/(aobus-[\w-]+)\.md#options\) \| (.+) \|$", line)
        if row:
            listed.extend(f"{row[1]}.{key}" for key in re.findall(r"`(\w+)`", row[2]))
    if sorted(listed) != sorted(options):
        sys.exit(f"{path}: expected {sorted(options)}, found {sorted(listed)}")


def check_reference(path: Path, text: str, options: dict[str, str]) -> None:
    alias = path.stem
    if not text.startswith(f"# {alias}\n"):
        sys.exit(f"{path}: expected '# {alias}'")
    expected = {
        k.split(".")[1]: v for k, v in options.items() if k.startswith(alias + ".")
    }
    section = text.partition("\n## Options\n")[2].partition("\n## ")[0]
    rows = re.findall(
        r"^\| `(\w+)` \| [^|\n]+ \| `([^`\n]+)` \|$", section, re.MULTILINE
    )
    if sorted(rows) != sorted(expected.items()):
        sys.exit(f"{path}: expected {expected}, found {rows}")
    if not expected and "This check has no options." not in section:
        sys.exit(f"{path}: missing no-options statement")


def check_links(path: Path, text: str) -> None:
    prose = re.sub(r"^```.*?^```$", "", text, flags=re.MULTILINE | re.DOTALL)
    for link in re.findall(r"\[[^\]\n]+\]\(([^)]+)\)", prose):
        url = urlsplit(link)
        if url.scheme:
            continue
        target = path.parent / unquote(url.path) if url.path else path
        if not target.exists():
            sys.exit(f"{path}: missing link target {link}")
        if url.fragment:
            headings = re.findall(
                r"^#{1,6} (.+)$", target.read_text(encoding="utf-8"), re.MULTILINE
            )
            if unquote(url.fragment) not in {
                re.sub(r"[^\w -]", "", h.lower()).replace(" ", "-") for h in headings
            }:
                sys.exit(f"{path}: missing heading for {link}")


def verify(empty_input: Path) -> None:
    config = '--config={Checks: "-*,aobus-*"}'
    registered = aliases(config)
    options = dump_options(config)
    pages = sorted(CHECKS.glob("*/*.md"))
    index = ROOT / "CHECKS.md"
    catalog = index.read_text(encoding="utf-8")
    if not registered or sorted(p.stem for p in pages) != registered:
        sys.exit(
            f"Registered: {registered}\nReference: {sorted(p.stem for p in pages)}"
        )
    check_option_index(options)
    for page in pages:
        if f"[`{page.stem}`]({page.relative_to(ROOT).as_posix()})" not in catalog:
            sys.exit(f"{index}: missing link to {page}")

    examples = 0
    for path in [
        ROOT / "README.md",
        index,
        ROOT / "CONTRIBUTING.md",
        *sorted((ROOT / "doc").rglob("*.md")),
    ]:
        text = path.read_text(encoding="utf-8")
        check_links(path, text)
        configs = re.findall(r"^```yaml\n(.*?)^```$", text, re.MULTILINE | re.DOTALL)
        if path in pages:
            check_reference(path, text, options)
            if not configs and any(k.startswith(path.stem + ".") for k in options):
                sys.exit(f"{path}: missing YAML example")
        for example in configs:
            print(f"Checking configuration in {path.relative_to(ROOT)}")
            arg = f"--config={example}"
            run(arg, "--verify-config")
            if "${PROJECT_ROOT}" in example:
                dumped = dump_options(arg)
                for line in example.splitlines():
                    key, _, value = line.strip().partition(": ")
                    value = value.strip("'")
                    if "${PROJECT_ROOT}" in value and dumped.get(key) != value:
                        sys.exit(f"{path}: --dump-config did not preserve {key}")
            if path in pages and path.stem not in aliases(arg):
                sys.exit(f"{path}: example does not enable {path.stem}")
            # Some checks validate option values only when analyzing a translation unit.
            run(
                arg,
                "--warnings-as-errors=clang-tidy-config",
                str(empty_input),
                "--",
                "-xc++",
                "-std=c++23",
            )
            examples += 1
    print(
        f"Manual: {len(pages)} checks, {len(options)} options, {examples} configurations"
    )


if __name__ == "__main__":
    host = host_command(*sys.argv[1:])
    with tempfile.TemporaryDirectory() as directory:
        empty = Path(directory) / "empty.cpp"
        empty.touch()
        verify(empty)
