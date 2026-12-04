"""Unit tests for scripts/odr_lint.py.

Each test seeds a synthetic tree of translation units and asserts what the lint
reports: a name with external linkage defined in two files fails it, a name each
file keeps to itself passes.
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import textwrap
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
SCRIPT = os.path.join(REPO_ROOT, "scripts", "odr_lint.py")


def lint(files: dict[str, str]) -> subprocess.CompletedProcess:
    """Run the lint over a tree holding the given files (relative path -> source)"""
    with tempfile.TemporaryDirectory() as tmp:
        for rel, source in files.items():
            path = os.path.join(tmp, rel)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w", encoding="utf-8") as f:
                f.write(textwrap.dedent(source))
        cmd = [sys.executable, SCRIPT, "--root", tmp, "--paths", "src", "tests"]
        return subprocess.run(cmd, capture_output=True, text=True, check=False)


FIXTURE = """
    #include <gtest/gtest.h>
    namespace multiscoper
    {
    class TimingTest : public ::testing::Test
    {
    protected:
        void SetUp() override { rate = %d; }
        int rate = 0;
    };
    TEST_F(TimingTest, Rate%d) { EXPECT_GT(rate, 0); }
    } // namespace multiscoper
"""


class OdrLintTests(unittest.TestCase):
    def assert_clean(self, files: dict[str, str]) -> None:
        result = lint(files)
        self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)

    def assert_duplicate(self, files: dict[str, str], name: str) -> str:
        result = lint(files)
        self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
        self.assertIn(f"{name} is defined in 2 translation units", result.stdout)
        return result.stdout

    def test_a_fixture_defined_in_two_test_files_fails_with_both_locations(self):
        out = self.assert_duplicate(
            {"tests/test_a.cpp": FIXTURE % (44100, 1), "tests/test_b.cpp": FIXTURE % (48000, 2)},
            "multiscoper::TimingTest",
        )
        self.assertIn("tests/test_a.cpp:5", out)
        self.assertIn("tests/test_b.cpp:5", out)

    def test_names_in_anonymous_namespaces_or_different_namespaces_do_not_collide(self):
        anonymous = "namespace multiscoper { namespace { struct Listener { int n = %d; }; } }\n"
        self.assert_clean({"tests/test_a.cpp": anonymous % 1, "tests/test_b.cpp": anonymous % 2})
        self.assert_clean(
            {
                "tests/test_a.cpp": "namespace a { struct Listener { int n = 1; }; }\n",
                "tests/test_b.cpp": "namespace b { struct Listener { int n = 2; }; }\n",
            }
        )

    def test_a_nested_namespace_declaration_is_the_same_namespace(self):
        self.assert_duplicate(
            {
                "src/a.cpp": "namespace multiscoper::detail { struct Cache { int n = 1; }; }\n",
                "src/b.cpp": "namespace multiscoper { namespace detail { struct Cache { int n = 2; }; } }\n",
            },
            "multiscoper::detail::Cache",
        )

    def test_local_and_nested_classes_and_mere_mentions_are_not_definitions(self):
        self.assert_clean(
            {
                "src/a.cpp": """
                    struct Probe;
                    struct Probe* reuse(struct Probe* p) { return p; }
                    class OuterA { struct Probe { int n = 1; }; };
                    void run() { struct Probe { int n = 2; } p; (void) p; }
                    auto const shader = R"(struct Probe { vec3 n; };)";
                    // struct Probe { int n; };
                """,
                "src/b.cpp": """
                    class OuterB { struct Probe { int n = 3; }; };
                    int main() { struct Probe { int n = 4; } p; return p.n; }
                """,
            }
        )

    def test_inline_constexpr_and_template_functions_collide_but_static_ones_do_not(self):
        for definition in (
            "inline int scale(int x) { return x * %d; }",
            "constexpr int scale(int x) { return x * %d; }",
            "template <typename T> T scale(T x) { return x * %d; }",
        ):
            with self.subTest(definition=definition):
                self.assert_duplicate(
                    {"src/a.cpp": definition % 2, "src/b.cpp": definition % 3},
                    "scale",
                )
        static = "static inline int scale(int x) { return x * %d; }"
        self.assert_clean({"src/a.cpp": static % 2, "src/b.cpp": static % 3})

    def test_extern_c_blocks_and_specialisations_keep_external_linkage(self):
        self.assert_duplicate(
            {
                "src/a.cpp": 'extern "C" { struct Shared { int n = 1; }; }\n',
                "src/b.cpp": 'extern "C" { struct Shared { int n = 2; }; }\n',
            },
            "Shared",
        )
        hash_spec = "namespace std { template <> struct hash<Id> { int k = %d; }; }\n"
        self.assert_duplicate({"src/a.cpp": hash_spec % 1, "src/b.cpp": hash_spec % 2}, "std::hash<Id>")

    def test_headers_are_not_translation_units(self):
        header = "#pragma once\nstruct Shared { int n = 1; };\n"
        self.assert_clean({"src/a.h": header, "tests/b.h": header})


if __name__ == "__main__":
    unittest.main()
