"""Unit tests for scripts/comment_lint.py.

Seeds synthetic headers and asserts which declarations the missing-doc check
reports: public undocumented functions only, with class scopes, comments and
string literals tracked correctly. The real headers are linted by the
CommentLint ctest; this file guards the lint logic itself.
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import textwrap
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
SCRIPT = os.path.join(REPO_ROOT, "scripts", "comment_lint.py")


def missing_docs(header: str) -> subprocess.CompletedProcess[str]:
    """Run only the missing-doc check over one header."""
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "include", "Api.h")
        os.makedirs(os.path.dirname(path))
        with open(path, "w", encoding="utf-8") as f:
            f.write(textwrap.dedent(header))
        cmd = [sys.executable, SCRIPT, "--root", tmp, "--doc-paths", "include", "--skip-empty-comments"]
        return subprocess.run(cmd, capture_output=True, text=True, check=False)


class MissingDocTests(unittest.TestCase):
    def assert_reports(self, header: str, *names: str) -> None:
        result = missing_docs(header)
        output = result.stdout + result.stderr
        for name in names:
            self.assertIn(name, output)
        self.assertEqual(result.returncode, 1 if names else 0, msg=output)

    def test_undocumented_public_method_is_reported(self):
        self.assert_reports(
            """
            struct Engine {
                void configureRouting();
            };
            """,
            "void configureRouting();",
        )

    def test_documented_method_passes(self):
        self.assert_reports(
            """
            struct Engine {
                /** Routes the inputs. */
                void configureRouting();
                /// Stops it.
                void stop();
            };
            """
        )

    def test_class_members_are_private_until_public(self):
        self.assert_reports(
            """
            class Engine {
                void hidden();
            public:
                void shown();
            };
            """,
            "void shown();",
        )
        self.assertNotIn("hidden", missing_docs("class E {\n    void hidden();\n};\n").stdout)

    def test_nested_class_does_not_leak_its_access_level(self):
        # Inner's public: must not make Outer's later private members public.
        self.assert_reports(
            """
            class Outer {
                class Inner {
                public:
                    /** Documented. */
                    void inner();
                };
                void outerPrivate();
            public:
                void outerPublic();
            };
            """,
            "void outerPublic();",
        )
        self.assertNotIn(
            "outerPrivate",
            missing_docs(
                "class Outer {\n    class Inner {\n    public:\n        /** D. */\n        void inner();\n"
                "    };\n    void outerPrivate();\n};\n"
            ).stdout,
        )

    def test_allman_brace_opens_the_class_scope(self):
        result = missing_docs(
            """
            class Engine
            {
                void hidden();
            };
            """
        )
        self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)

    def test_braces_in_comments_and_strings_do_not_close_the_class(self):
        # A '}' in a comment, a string or a multi-line block comment must not
        # end the class body, or the private member below would count as public.
        # Each private member follows a plain code line, so none counts as documented.
        result = missing_docs(
            """
            class Engine {
                // stray } in a comment
                int a = 0;
                void hiddenAfterLineComment();
                static constexpr const char* text = "}";
                void hiddenAfterString();
                /* block
                   } */
                int b = 0;
                void hiddenAfterBlockComment();
            };
            """
        )
        self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)

    def test_forward_declaration_does_not_open_a_scope(self):
        # `class Fwd;` must not make the next `{` (a struct) private.
        self.assert_reports(
            """
            class Fwd;
            struct Engine {
                void configureRouting();
            };
            """,
            "void configureRouting();",
        )


if __name__ == "__main__":
    unittest.main()
