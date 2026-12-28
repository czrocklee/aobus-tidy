# SPDX-License-Identifier: MIT

"""Look for advice that breaks or changes a program.

This writes random programs, applies the advice they get and lets the compiler
judge the result. It only finds errors in programs that the generators can write.
"""

import argparse
import os
import random
import shutil
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent))
from ctad import CtadBatch
from forward import ForwardBatch
from harness import Batch, Finding, Result, Tools
from initialization import BracesBatch, LocalStyleBatch

TARGETS: dict[str, type[Batch]] = {
    "ctad": CtadBatch,
    "local-style": LocalStyleBatch,
    "braces": BracesBatch,
    "forward": ForwardBatch,
}


def show(title: str, findings: list[Finding], limit: int) -> None:
    shortest = sorted(findings, key=lambda finding: (len(finding.text), finding.text))
    for finding in shortest[:limit]:
        print(f"\n{title}: {finding.error}" if finding.error else f"\n{title}")
        print("\n".join(f"  {line}" for line in finding.text.splitlines()))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tidy")
    parser.add_argument("built_plugin")
    parser.add_argument("target", choices=TARGETS)
    parser.add_argument("includes", nargs="*")
    parser.add_argument("--plugin", help="another build of the plugin")
    parser.add_argument("--seed", type=int, help="repeat the run with this seed")
    parser.add_argument("--batches", type=int, default=40, help="files to generate")
    parser.add_argument(
        "-j", type=int, default=min(8, os.cpu_count() or 1), help="parallel batches"
    )
    parser.add_argument("--show", type=int, default=5, help="errors to print")
    parser.add_argument(
        "--unreported", type=int, default=0, help="cases without advice to print"
    )
    options = parser.parse_args()
    if options.j < 1 or options.batches < 1:
        parser.error("-j and --batches must be positive")
    plugin = options.plugin or options.built_plugin
    if not Path(plugin).is_file():
        parser.error(f"build the plugin first: {plugin}")
    compiler = Path(options.tidy).resolve().with_name("clang++")
    if not compiler.is_file():
        parser.error(f"clang++ must be next to clang-tidy: {compiler}")
    tools = Tools(options.tidy, str(compiler), plugin, options.includes)
    # A fixed default would only repeat the programs of earlier runs.
    seed = random.randrange(1_000_000) if options.seed is None else options.seed
    print(f"{options.target}: seed {seed}, {options.batches} batches", flush=True)
    # bazel run can also set test variables, but needs a normal temporary directory.
    outputs = None
    if not os.environ.get("BUILD_WORKSPACE_DIRECTORY"):
        outputs = os.environ.get("TEST_UNDECLARED_OUTPUTS_DIR") or None
    workspace = Path(tempfile.mkdtemp(prefix="aobus-tidy-fuzz.", dir=outputs))

    def run(index: int) -> Result:
        directory = workspace / str(index)
        directory.mkdir()
        rng = random.Random(f"{seed}/{index}")
        return TARGETS[options.target](rng, tools, directory).run()

    total = Result()
    try:
        with ThreadPoolExecutor(max_workers=options.j) as workers:
            for result in workers.map(run, range(options.batches)):
                total.add(result)
    except RuntimeError as error:
        sys.exit(f"{error}\nFiles: {workspace}")
    show("WRONG", total.wrong, options.show)
    show("NO ADVICE", total.unreported, options.unreported)
    print(
        f"{total.valid} valid programs, {total.reported} with advice, "
        f"{len(total.wrong)} wrong; the advice would also fit "
        f"{len(total.unreported)} others"
    )
    if not total.reported:
        sys.exit(f"The check reported nothing. Files: {workspace}")
    if total.wrong:
        print(f"Edited programs: {workspace}/*/wrong.*")
        return 1
    shutil.rmtree(workspace)
    return 0


if __name__ == "__main__":
    sys.exit(main())
