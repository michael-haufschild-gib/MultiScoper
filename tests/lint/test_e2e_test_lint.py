"""Unit tests for scripts/e2e_test_lint.py.

Seeds synthetic pytest files and asserts which patterns the lint rejects:
disabled tests always, sleeps and inline skips unless an allow marker with a
rationale says why. The real e2e suite is linted by the E2ETestLint ctest;
this file guards the lint logic itself.
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import textwrap
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
SCRIPT = os.path.join(REPO_ROOT, "scripts", "e2e_test_lint.py")


def lint(source: str, name: str = "test_sample.py") -> subprocess.CompletedProcess[str]:
    with tempfile.TemporaryDirectory() as tmp:
        os.makedirs(os.path.join(tmp, "tests", "e2e", "scenarios"))
        with open(os.path.join(tmp, "tests", "e2e", name), "w", encoding="utf-8") as f:
            f.write(textwrap.dedent(source))
        cmd = [sys.executable, SCRIPT, "--root", tmp]
        return subprocess.run(cmd, capture_output=True, text=True, check=False)


class E2ETestLintTests(unittest.TestCase):
    def assert_fails(self, source: str, reason: str, name: str = "test_sample.py") -> None:
        result = lint(source, name)
        self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
        self.assertIn(reason, result.stdout)

    def assert_passes(self, source: str, name: str = "test_sample.py") -> None:
        result = lint(source, name)
        self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)

    def test_skip_decorator_is_rejected_even_with_an_allow_marker(self):
        self.assert_fails(
            """
            import pytest

            @pytest.mark.skip  # e2e-lint: allow - flaky on CI
            def test_x():
                assert True
            """,
            "skip decorator",
        )

    def test_xfail_in_parametrize_is_rejected(self):
        self.assert_fails(
            """
            import pytest

            @pytest.mark.parametrize("v", [pytest.param(1, marks=pytest.mark.xfail)])
            def test_x(v):
                assert v
            """,
            "xfail in parametrize",
        )

    def test_sleep_in_a_test_file_is_rejected(self):
        self.assert_fails(
            """
            import time

            def test_x():
                time.sleep(0.5)
            """,
            "time.sleep()",
        )

    def test_sleep_with_a_rationale_is_allowed(self):
        self.assert_passes(
            """
            import time

            def test_x():
                time.sleep(0.1)  # e2e-lint: allow - probes for the absence of an async effect
            """
        )

    def test_allow_marker_without_a_rationale_does_not_count(self):
        self.assert_fails(
            """
            import time

            def test_x():
                time.sleep(0.1)  # e2e-lint: allow
            """,
            "time.sleep()",
        )

    def test_sleep_in_test_infrastructure_is_allowed(self):
        # Polling helpers outside test_*.py files may sleep between polls.
        self.assert_passes(
            """
            import time

            def poll():
                time.sleep(0.05)
            """,
            name="helpers.py",
        )

    def test_inline_skip_is_rejected(self):
        self.assert_fails(
            """
            import pytest

            def test_x():
                pytest.skip("not ready")
            """,
            "pytest.skip()",
        )

    def test_suppressed_timeout_is_rejected_in_infrastructure_too(self):
        self.assert_fails(
            """
            import contextlib

            def settle(client):
                with contextlib.suppress(TimeoutError):
                    client.wait_until(lambda: False, timeout_s=1.0)
            """,
            "suppressed TimeoutError",
            name="scenario_helpers.py",
        )

    def test_except_timeout_into_continue_is_rejected(self):
        self.assert_fails(
            """
            def test_x(editor):
                for eid in ["a", "b"]:
                    try:
                        editor.wait_for_visible(eid)
                    except TimeoutError:
                        continue
            """,
            "except TimeoutError: pass/continue",
        )

    def test_except_timeout_that_fails_the_test_is_allowed(self):
        self.assert_passes(
            """
            import pytest

            def test_x(editor):
                try:
                    editor.wait_for_visible("dialog")
                except TimeoutError as timeout:
                    pytest.fail(f"dialog never appeared: {timeout}")
            """
        )

    def test_fixed_wait_step_in_a_scenario_is_rejected(self):
        self.assert_fails(
            """
            - name: "Add pane"
              steps:
                - action: {add_pane: {name: "Second"}}
                - wait: 300ms
                - check:
                    - {check: pane_count, expected: 2}
            """,
            "fixed wait step",
            name="scenarios/panes.yaml",
        )

    def test_a_scenario_whose_action_waits_for_a_state_passes(self):
        self.assert_passes(
            """
            - name: "Add pane"
              steps:
                - action: {add_pane: {name: "Second"}}
                  wait_for: {check: pane_count, expected: 2}
            """,
            name="scenarios/panes.yaml",
        )

    def test_a_listed_file_that_does_not_exist_is_an_error(self):
        result = subprocess.run(
            [sys.executable, SCRIPT, "--files", "tests/e2e/test_missing_file.py"],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, 2, msg=result.stdout + result.stderr)
        self.assertIn("not found", result.stderr)


if __name__ == "__main__":
    unittest.main()
