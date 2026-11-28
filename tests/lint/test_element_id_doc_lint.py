"""Unit tests for scripts/element_id_doc_lint.py.

Seeds a synthetic registry document and source tree and asserts which
documented IDs the lint accepts: whole literals, a parent plus "_suffix"
literals, run-time parts written as {placeholders}. The real registry is
linted by the ElementIdDocLint ctest; this file guards the lint logic itself.
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import textwrap
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
SCRIPT = os.path.join(REPO_ROOT, "scripts", "element_id_doc_lint.py")

SOURCE = """
    void Section::build()
    {
        toggle_ = std::make_unique<MultiScoperToggle>(theme, "Tooltips", "sidebar_options_tooltipsToggle");
        picker_->setTestId(testId + "_hex");
        item->setTestId("sidebar_oscillators_item_" + id);
        delete_->setTestId(itemId + "_delete");
        // Old name, kept here only in a comment: "toolbar_settingsBtn"
        label_ = "Options";
        letter_ = "op";
    }
"""


def lint(rows: list[str], source: str = SOURCE) -> subprocess.CompletedProcess[str]:
    with tempfile.TemporaryDirectory() as tmp:
        os.makedirs(os.path.join(tmp, "docs"))
        os.makedirs(os.path.join(tmp, "src"))
        table = ["| ID | Component |", "|----|-----------|"] + [f"| `{row}` | Thing |" for row in rows]
        with open(os.path.join(tmp, "docs", "test-element-ids.md"), "w", encoding="utf-8") as f:
            f.write("# Test Element IDs\n\n" + "\n".join(table) + "\n")
        with open(os.path.join(tmp, "src", "Section.cpp"), "w", encoding="utf-8") as f:
            f.write(textwrap.dedent(source))
        cmd = [sys.executable, SCRIPT, "--root", tmp]
        return subprocess.run(cmd, capture_output=True, text=True, check=False)


class ElementIdDocLintTests(unittest.TestCase):
    def assert_stale(self, rows: list[str], stale_id: str) -> None:
        result = lint(rows)
        self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
        self.assertIn(f"`{stale_id}` is built by no string literal", result.stdout)

    def test_ids_the_code_registers_pass(self) -> None:
        result = lint(
            [
                "sidebar_options_tooltipsToggle",
                "sidebar_options_tooltipsToggle_hex",
                "sidebar_oscillators_item_{oscillatorId}",
                "sidebar_oscillators_item_{oscillatorId}_delete",
            ]
        )
        self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)
        self.assertIn("documented IDs: 4", result.stdout)

    def test_an_id_no_literal_builds_is_stale(self) -> None:
        self.assert_stale(
            ["sidebar_options_tooltipsToggle", "settingsDropdown_layout1Btn"], "settingsDropdown_layout1Btn"
        )

    def test_an_id_quoted_only_in_a_comment_is_stale(self) -> None:
        self.assert_stale(["toolbar_settingsBtn"], "toolbar_settingsBtn")

    def test_literals_join_only_through_underscore_suffixes(self) -> None:
        # "op" + "sidebar_options_tooltipsToggle" are both literals, but code never glues IDs that way
        self.assert_stale(["opsidebar_options_tooltipsToggle"], "opsidebar_options_tooltipsToggle")

    def test_a_suffix_after_a_placeholder_must_be_a_literal(self) -> None:
        self.assert_stale(
            ["sidebar_oscillators_item_{oscillatorId}_deleteBtn"], "sidebar_oscillators_item_{oscillatorId}_deleteBtn"
        )

    def test_a_suffix_cannot_start_an_id(self) -> None:
        self.assert_stale(["_hex"], "_hex")

    def test_an_id_documented_twice_fails(self) -> None:
        result = lint(["sidebar_options_tooltipsToggle", "sidebar_options_tooltipsToggle"])
        self.assertEqual(result.returncode, 1, msg=result.stdout)
        self.assertIn("is also documented on line", result.stdout)

    def test_a_registry_without_rows_fails(self) -> None:
        result = lint([])
        self.assertEqual(result.returncode, 1, msg=result.stdout)
        self.assertIn("no | `id` | rows found", result.stdout)


if __name__ == "__main__":
    unittest.main()
