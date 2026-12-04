#!/usr/bin/env python3
"""The repository's lint suite: every whole-tree lint and its arguments, defined once.

ctest registers one test per lint here (label "lint"), the CMake lint target runs
the suite, and CI's lint job runs it, so a lint, its paths and its thresholds
cannot drift between them. Two lints run outside it: Ruff, whose configuration is
ruff.toml, and clang-tidy, which needs a build's compile database
(scripts/clang_tidy_lint.py).

    python3 scripts/lint_suite.py                    # every lint
    python3 scripts/lint_suite.py --only OdrLint     # some of them
    python3 scripts/lint_suite.py --list             # their names

Exit codes: 0 every selected lint passed, 1 one or more failed, 2 usage error.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
SCRIPTS = REPO / "scripts"

# Source trees: the plugin (include, src) and the code that builds against it.
PLUGIN = ["include", "src"]
ALL_CPP = [*PLUGIN, "tests", "test_harness", "benchmarks", "fuzz"]
TRANSLATION_UNITS = ["src", "tests", "test_harness", "benchmarks", "fuzz"]

# name -> arguments after the script; {root} is the tree being linted.
LINTS: dict[str, list[str]] = {
    "FormatLint": ["format_lint.py", "--root", "{root}", "--paths", *ALL_CPP],
    "SizeLimitsLint": [
        "size_lint.py",
        "--root",
        "{root}",
        "--paths",
        *ALL_CPP,
        "--max-file-lines",
        "500",
        "--max-function-lines",
        "75",
    ],
    # ADR-008: one assertion is the floor; the existence-only and tautology rules do the work.
    "TestQualityLint": ["test_quality_lint.py", "--root", "{root}", "--paths", "tests", "--min-assertions", "1"],
    "SourceRegistryLint": ["source_registry_lint.py", "--root", "{root}"],
    "TodoLint": ["todo_lint.py", "--root", "{root}", "--paths", *PLUGIN],
    "ArchitectureLint": ["architecture_lint.py", "--root", "{root}", "--paths", *PLUGIN],
    "CommentLint": [
        "comment_lint.py",
        "--root",
        "{root}",
        "--paths",
        *ALL_CPP,
        "--doc-paths",
        "include",
        "--max-violations",
        "0",
    ],
    # Plugin-code rules (no stdio logging, ADR-019); test tools may write to stderr.
    "ForbiddenPatternsLint": ["forbidden_patterns_lint.py", "--root", "{root}", "--paths", *PLUGIN],
    "HarnessMtCaptureLint": [
        "harness_mt_capture_lint.py",
        "--root",
        "{root}",
        "--paths",
        "test_harness/src",
        "test_harness/include",
    ],
    "OdrLint": ["odr_lint.py", "--root", "{root}", "--paths", *TRANSLATION_UNITS],
    "E2ETestLint": ["e2e_test_lint.py", "--root", "{root}"],
    "ElementIdDocLint": ["element_id_doc_lint.py", "--root", "{root}"],
    # The lint scripts' own tests: synthetic trees, so they ignore --root.
    "LintScriptsUnitTests": ["-m", "unittest", "discover", "--start-directory", str(REPO / "tests" / "lint")],
}


def command(name: str, root: Path) -> list[str]:
    """The command line that runs one lint over root"""
    args = [arg.replace("{root}", str(root)) for arg in LINTS[name]]
    if args[0] != "-m":
        args[0] = str(SCRIPTS / args[0])
    return [sys.executable, *args]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", type=Path, default=REPO, help="Tree to lint (default: this repository)")
    parser.add_argument("--only", nargs="+", metavar="NAME", help="Run these lints only")
    parser.add_argument("--list", action="store_true", help="Print the lint names, one per line, and exit")
    args = parser.parse_args(argv)

    if args.list:
        print("\n".join(LINTS))
        return 0
    selected = args.only or list(LINTS)
    unknown = [name for name in selected if name not in LINTS]
    if unknown:
        print(f"Unknown lint(s): {', '.join(unknown)}. Lints: {', '.join(LINTS)}", file=sys.stderr)
        return 2

    root = args.root.resolve()
    grouped = os.environ.get("GITHUB_ACTIONS") == "true"
    failed: list[str] = []
    for name in selected:
        print(f"::group::{name}" if grouped else f"=== {name}", flush=True)
        returncode = subprocess.run(command(name, root), cwd=REPO, check=False).returncode
        if grouped:
            print("::endgroup::", flush=True)
        if returncode != 0:
            failed.append(name)
            print(f"::error::{name} failed (exit {returncode})" if grouped else f"{name} FAILED (exit {returncode})")

    if failed:
        print(f"Lint suite: {len(failed)} of {len(selected)} failed: {', '.join(failed)}")
        return 1
    print(f"Lint suite: all {len(selected)} passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
