# SPDX-License-Identifier: MIT

"""Compile generated cases, apply the advice they get, and compile them again."""

import random
import re
import subprocess
from abc import ABC, abstractmethod
from dataclasses import dataclass, field
from pathlib import Path


@dataclass(frozen=True)
class Tools:
    tidy: str
    compiler: str
    plugin: str
    includes: list[str]

    def flags(self) -> list[str]:
        system = [f"-isystem{path}" for path in self.includes]
        # Suppressing warnings would also hide errors: -Wno-everything those that Clang
        # treats as warnings, such as narrowing, and -w those of -Werror below.
        return ["-xc++", "-std=c++23", "-ferror-limit=0", *system]

    def compile(self, path: Path) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [
                self.compiler,
                "-fsyntax-only",
                "-fno-caret-diagnostics",
                "-fno-color-diagnostics",
                *self.flags(),
                # These would destroy an incomplete class or use a missing definition.
                "-Werror=delete-incomplete",
                "-Werror=undefined-var-template",
                str(path),
            ],
            check=False,
            text=True,
            capture_output=True,
            timeout=120,
        )

    def emit(self, path: Path) -> list[str]:
        """The LLVM IR of every function and variable, also of unused ones."""
        result = subprocess.run(
            [
                self.compiler,
                "-S",
                "-emit-llvm",
                "-O0",
                "-femit-all-decls",
                "-Wno-everything",
                *self.flags(),
                str(path),
                "-o",
                "-",
            ],
            check=False,
            text=True,
            capture_output=True,
            timeout=120,
        )
        if result.returncode:
            raise RuntimeError(f"the compiler failed on {path}:\n{result.stderr}")
        return result.stdout.splitlines()

    def check(self, alias: str, path: Path) -> dict[int, list[str]]:
        """The messages for each line."""
        result = subprocess.run(
            [
                self.tidy,
                f"--load={self.plugin}",
                "--config={}",
                f"--checks=-*,{alias}",
                "--quiet",
                "--use-color=false",
                str(path),
                "--",
                *self.flags(),
            ],
            check=False,
            text=True,
            capture_output=True,
            timeout=120,
        )
        if result.returncode or "-load request ignored" in result.stderr:
            output = result.stdout + result.stderr
            raise RuntimeError(f"clang-tidy failed on {path}:\n{output[-3000:]}")
        messages: dict[int, list[str]] = {}
        for line in result.stdout.splitlines():
            if match := re.match(r".+?:(\d+):\d+: warning: (.*)", line):
                messages.setdefault(int(match[1]), []).append(match[2])
        return messages


@dataclass
class Source:
    """A file in which each case has lines of its own."""

    lines: list[str]
    # The case at a line of a file. Headers can also belong to a case.
    places: dict[tuple[str, int], int] = field(default_factory=dict)

    def append(self, name: str, line: str, case: int) -> None:
        self.lines.append(line)
        self.places[name, len(self.lines)] = case


@dataclass(frozen=True)
class Finding:
    text: str
    error: str = ""


@dataclass
class Result:
    valid: int = 0
    reported: int = 0
    wrong: list[Finding] = field(default_factory=list)
    unreported: list[Finding] = field(default_factory=list)

    def add(self, other: "Result") -> None:
        self.valid += other.valid
        self.reported += other.reported
        self.wrong += other.wrong
        self.unreported += other.unreported


class Batch(ABC):
    """Random cases that share one file. An edit applies the advice for a case."""

    alias: str
    suffix = ".cpp"
    check_group_size = 0

    def __init__(self, rng: random.Random, tools: Tools, directory: Path) -> None:
        self.rng = rng
        self.tools = tools
        self.directory = directory

    @abstractmethod
    def generate(self) -> int:
        """Create the cases and return their number."""

    @abstractmethod
    def source(self, name: str, cases: list[int], edits: dict[int, str]) -> Source: ...

    @abstractmethod
    def edit(self, case: int, messages: list[str]) -> str:
        """The edit that the messages ask for, or an empty string for other advice."""

    @abstractmethod
    def usual_edit(self, case: int) -> str:
        """The edit to try on a case without advice."""

    @abstractmethod
    def describe(self, case: int, edit: str) -> str: ...

    def changes(self, edits: dict[int, str]) -> dict[int, str]:
        """What the edits change in cases that still compile, if a batch can tell."""
        del edits
        return {}

    def write(self, stem: str, cases: list[int], edits: dict[int, str]) -> Source:
        path = self.directory / (stem + self.suffix)
        source = self.source(path.name, cases, edits)
        path.write_text("\n".join(source.lines) + "\n", encoding="utf-8")
        return source

    def compile(
        self, stem: str, cases: list[int], edits: dict[int, str]
    ) -> dict[int, str]:
        """Return the first error of the cases that visibly fail together."""
        places = self.write(stem, cases, edits).places
        path = self.directory / (stem + self.suffix)
        result = self.tools.compile(path)
        if not result.returncode:
            return {}
        failure = RuntimeError(
            f"the compiler exited with {result.returncode} on {path}:\n{result.stderr}"
        )
        if result.returncode != 1 or not cases:
            raise failure
        unknown = -1
        errors: list[tuple[int, str]] = []
        level = ""
        for line in result.stderr.splitlines():
            match = re.match(
                r"(.+?):(\d+):\d+: (?:fatal )?(error|warning|note): (.*)", line
            )
            if match is None:
                if "error: " in line:
                    raise failure
                continue
            case = places.get((Path(match[1]).name, int(match[2])), unknown)
            if match[3] != "note":
                level = match[3]
            if match[3] == "error":
                errors.append((case, match[4]))
            elif match[3] == "note" and level == "error" and errors[-1][0] == unknown:
                # A note can name the case for an error in a library header.
                errors[-1] = (case, errors[-1][1])
        if not errors:
            raise failure
        failures: dict[int, str] = {}
        for case, message in errors:
            failures.setdefault(case, message)
        if unknown in failures:
            # A broken prelude can also cause errors on the individual case lines.
            self.compile(stem + "-prelude", [], {})
            del failures[unknown]
        if failures:
            return failures
        if len(cases) == 1:
            return {cases[0]: errors[0][1]}
        middle = len(cases) // 2
        failures = self.compile(stem, cases[:middle], edits)
        failures.update(self.compile(stem, cases[middle:], edits))
        if not failures:
            raise failure
        return failures

    def failures(
        self, stem: str, cases: list[int], edits: dict[int, str]
    ) -> dict[int, str]:
        """Return an error for each case that fails.

        The compiler reports a broken library class only where it is first used, so
        one case can hide the error of another.
        """
        found: dict[int, str] = {}
        while errors := self.compile(
            stem, [case for case in cases if case not in found], edits
        ):
            found.update(errors)
        return found

    def run(self) -> Result:
        cases = list(range(self.generate()))
        invalid = self.failures("before", cases, {})
        cases = [case for case in cases if case not in invalid]

        before = self.directory / ("before" + self.suffix)
        edits = {}
        size = self.check_group_size or max(1, len(cases))
        for start in range(0, len(cases), size):
            places = self.write("before", cases[start : start + size], {}).places
            for line, messages in self.tools.check(self.alias, before).items():
                case = places.get((before.name, line))
                if case is not None and (edit := self.edit(case, messages)):
                    edits[case] = edit
        wrong = self.failures("after", cases, edits)
        kept = {case: edit for case, edit in edits.items() if case not in wrong}
        wrong |= self.changes(kept)
        if wrong:
            self.write("wrong", list(wrong), edits)

        others = {case: self.usual_edit(case) for case in cases if case not in edits}
        needed = self.failures("unreported", list(others), others)
        needed |= self.changes(
            {case: edit for case, edit in others.items() if case not in needed}
        )
        return Result(
            valid=len(cases),
            reported=len(edits),
            wrong=[
                Finding(self.describe(case, edits.get(case, "")), error)
                for case, error in wrong.items()
            ],
            unreported=[
                Finding(self.describe(case, edit))
                for case, edit in others.items()
                if case not in needed
            ],
        )


@dataclass(frozen=True)
class Rewrite:
    """A program on one line, and the same program after each kind of advice.

    An edit applies if its key is part of the message.
    """

    text: str
    edits: dict[str, str]


class RewriteBatch(Batch):
    """Cases that need no files of their own. Each gets a namespace."""

    prelude: str
    count: int

    @abstractmethod
    def make(self) -> Rewrite: ...

    def generate(self) -> int:
        self.cases = [self.make() for _ in range(self.count)]
        return self.count

    def source(self, name: str, cases: list[int], edits: dict[int, str]) -> Source:
        result = Source(self.prelude.strip().splitlines())
        for case in cases:
            text = edits.get(case, self.cases[case].text)
            result.append(name, f"namespace n{case} {{ {text} }}", case)
        return result

    def edit(self, case: int, messages: list[str]) -> str:
        for fragment, text in self.cases[case].edits.items():
            if any(fragment in message for message in messages):
                return text
        return ""

    def usual_edit(self, case: int) -> str:
        return next(iter(self.cases[case].edits.values()))

    def describe(self, case: int, edit: str) -> str:
        return f"{self.cases[case].text}\n->\n{edit}"
