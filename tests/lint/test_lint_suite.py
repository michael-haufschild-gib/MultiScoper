"""Unit tests for scripts/lint_suite.py, the one place every lint is defined.

ctest, the CMake lint target and CI's lint job all run the lints through the
suite, so a lint script it leaves out runs nowhere, and a failing lint must fail
the suite without stopping the lints after it.
"""

from __future__ import annotations

import importlib.util
import os
import subprocess
import sys
import tempfile
import textwrap
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SCRIPT = REPO_ROOT / "scripts" / "lint_suite.py"
_spec = importlib.util.spec_from_file_location("lint_suite", SCRIPT)
assert _spec is not None and _spec.loader is not None
lint_suite = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(lint_suite)

# Needs a build's compile database, so CI and ctest run it on their own.
OUTSIDE_THE_SUITE = {"clang_tidy_lint.py"}


def run_suite(*args: str) -> subprocess.CompletedProcess:
    env = {key: value for key, value in os.environ.items() if key != "GITHUB_ACTIONS"}
    return subprocess.run([sys.executable, str(SCRIPT), *args], capture_output=True, text=True, check=False, env=env)


class LintSuiteTests(unittest.TestCase):
    def test_every_lint_script_runs_in_the_suite(self):
        in_suite = {args[0] for args in lint_suite.LINTS.values()}
        scripts = {path.name for path in (REPO_ROOT / "scripts").glob("*_lint.py")}
        missing = scripts - in_suite - OUTSIDE_THE_SUITE
        self.assertEqual(missing, set(), "lint scripts that nothing runs: add them to LINTS in scripts/lint_suite.py")
        self.assertEqual(in_suite - {"-m"} - scripts, set(), "LINTS names a script that does not exist")

    def test_a_failing_lint_fails_the_suite_and_the_lints_after_it_still_run(self):
        with tempfile.TemporaryDirectory() as tmp:
            twin = "namespace multiscoper { struct Twin { int n = %d; }; }\n"
            for name, n in (("a", 1), ("b", 2)):
                Path(tmp, "src").mkdir(exist_ok=True)
                Path(tmp, "src", f"{name}.cpp").write_text(twin % n, encoding="utf-8")
            Path(tmp, "include").mkdir()
            Path(tmp, "include", "Later.h").write_text(
                textwrap.dedent("""\
                    #pragma once
                    // TODO: finish
                """),
                encoding="utf-8",
            )

            result = run_suite("--root", tmp, "--only", "OdrLint", "TodoLint")

        self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
        self.assertIn("multiscoper::Twin is defined in 2 translation units", result.stdout)
        self.assertIn("TODO", result.stdout)
        self.assertIn("Lint suite: 2 of 2 failed: OdrLint, TodoLint", result.stdout)

    def test_a_clean_tree_passes(self):
        with tempfile.TemporaryDirectory() as tmp:
            Path(tmp, "src").mkdir()
            Path(tmp, "src", "a.cpp").write_text("namespace { struct Only { int n = 1; }; }\n", encoding="utf-8")
            result = run_suite("--root", tmp, "--only", "OdrLint", "TodoLint")
        self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)
        self.assertIn("Lint suite: all 2 passed", result.stdout)

    def test_an_unknown_lint_is_a_usage_error_that_lists_the_lints(self):
        result = run_suite("--only", "OdrLint", "Spelling")
        self.assertEqual(result.returncode, 2)
        self.assertIn("Unknown lint(s): Spelling", result.stderr)
        self.assertIn("OdrLint", result.stderr)


if __name__ == "__main__":
    unittest.main()
