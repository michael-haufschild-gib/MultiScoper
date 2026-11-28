"""Unit tests for scripts/test_quality_lint.py.

Covers the sanitizer and the existence-only / tautology detectors with
hand-crafted fixtures, so the CI gate keeps rejecting shallow tests
even when the author reflows them across multiple lines.

The goal is not to re-test the real repo (the ctest target does that);
it is to pin the linter's behaviour against specific regressions that
formatting could otherwise sneak past.
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import textwrap
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
SCRIPT = os.path.join(REPO_ROOT, "scripts", "test_quality_lint.py")


def write(path: str, content: str) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(textwrap.dedent(content))


def run_script(root: str, paths=("tests",), min_assertions: int = 1):
    cmd = [
        sys.executable,
        SCRIPT,
        "--root",
        root,
        "--paths",
        *paths,
        "--min-assertions",
        str(min_assertions),
    ]
    # S603: the executable is sys.executable and the script path is repo-fixed;
    # all other args come from hand-rolled fixtures in this file.
    return subprocess.run(
        cmd,
        capture_output=True,
        text=True,
        check=False,
        timeout=60,
    )


class TestQualityLintTests(unittest.TestCase):
    def test_catches_single_line_existence_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            write(
                os.path.join(tmp, "tests", "test_shallow.cpp"),
                """
                #include <gtest/gtest.h>
                TEST(ShallowSuite, OnlyExistence) {
                    auto value = make();
                    EXPECT_TRUE(value.has_value());
                    EXPECT_NE(value, nullptr);
                }
                """,
            )
            result = run_script(tmp)
            self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
            self.assertIn("existence-only", result.stdout)

    def test_catches_wrapped_existence_only_assertions(self):
        # Regression: wrapped `EXPECT_TRUE(\n    x.has_value())` and
        # `EXPECT_GT(\n    items.size(), 0)` used to slip past the
        # per-line matcher.
        with tempfile.TemporaryDirectory() as tmp:
            write(
                os.path.join(tmp, "tests", "test_shallow_wrapped.cpp"),
                """
                #include <gtest/gtest.h>
                TEST(ShallowSuite, WrappedOnlyExistence) {
                    auto value = make();
                    EXPECT_TRUE(
                        value.has_value());
                    EXPECT_GT(
                        items.size(), 0);
                }
                """,
            )
            result = run_script(tmp)
            self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
            self.assertIn("existence-only", result.stdout)

    def test_expect_that_does_not_excuse_existence_only(self):
        # EXPECT_THAT matchers (NotNull/IsEmpty) only check structural
        # properties. A test whose assertions are existence-only must NOT
        # slip through just because one of them happens to be EXPECT_THAT.
        with tempfile.TemporaryDirectory() as tmp:
            write(
                os.path.join(tmp, "tests", "test_shallow_that.cpp"),
                """
                #include <gtest/gtest.h>
                #include <gmock/gmock.h>
                TEST(ShallowSuite, OnlyNullAndThat) {
                    auto* ptr = getThing();
                    EXPECT_NE(ptr, nullptr);
                    EXPECT_THAT(ptr, testing::NotNull());
                }
                """,
            )
            result = run_script(tmp)
            self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
            self.assertIn("existence-only", result.stdout)

    def test_allows_behavioral_assertions(self):
        with tempfile.TemporaryDirectory() as tmp:
            write(
                os.path.join(tmp, "tests", "test_ok.cpp"),
                """
                #include <gtest/gtest.h>
                TEST(BehaviorSuite, ChecksValues) {
                    auto result = compute(2, 3);
                    EXPECT_EQ(result, 5);
                    EXPECT_NEAR(other(), 1.0f, 0.001f);
                }
                """,
            )
            result = run_script(tmp)
            self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)

    def test_catches_zero_assertions(self):
        with tempfile.TemporaryDirectory() as tmp:
            write(
                os.path.join(tmp, "tests", "test_empty.cpp"),
                """
                #include <gtest/gtest.h>
                TEST(EmptySuite, NoAsserts) {
                    int x = 1;
                    (void) x;
                }
                """,
            )
            result = run_script(tmp)
            self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
            self.assertIn("zero assertions", result.stdout)

    def test_assertions_in_a_file_local_helper_count_for_the_caller(self):
        with tempfile.TemporaryDirectory() as tmp:
            write(
                os.path.join(tmp, "tests", "test_helper.cpp"),
                """
                #include <gtest/gtest.h>
                namespace {
                void expectPoint(Point point, float side, float mid)
                {
                    EXPECT_FLOAT_EQ(point.side, side);
                    EXPECT_FLOAT_EQ(point.mid, mid);
                }
                }
                TEST(HelperSuite, AssertsThroughHelper) {
                    expectPoint(toStereoField(0.8f, 0.8f), 0.0f, 0.8f);
                }
                """,
            )
            result = run_script(tmp)
            self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)

    def test_an_existence_only_helper_does_not_excuse_a_shallow_test(self):
        with tempfile.TemporaryDirectory() as tmp:
            write(
                os.path.join(tmp, "tests", "test_helper.cpp"),
                """
                #include <gtest/gtest.h>
                static void expectMade(const Widget* widget) { EXPECT_NE(widget, nullptr); }
                TEST(HelperSuite, OnlyChecksExistence) {
                    expectMade(make());
                }
                """,
            )
            result = run_script(tmp)
            self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
            self.assertIn("existence-only", result.stdout)

    def test_a_helper_that_asserts_through_other_helpers_counts(self):
        with tempfile.TemporaryDirectory() as tmp:
            write(
                os.path.join(tmp, "tests", "test_helper.cpp"),
                """
                #include <gtest/gtest.h>
                void expectSound(const Order& order)
                {
                    ASSERT_FALSE(order.empty());
                    expectSorted(order);
                }
                void expectSorted(const Order& order) { EXPECT_TRUE(std::is_sorted(order.begin(), order.end())); }
                TEST(HelperSuite, AssertsThroughNestedHelpers) {
                    expectSound(makeOrder());
                }
                """,
            )
            result = run_script(tmp)
            self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)

    def test_nested_existence_only_helpers_do_not_excuse_a_shallow_test(self):
        with tempfile.TemporaryDirectory() as tmp:
            write(
                os.path.join(tmp, "tests", "test_helper.cpp"),
                """
                #include <gtest/gtest.h>
                void expectMade(const Widget* widget) { EXPECT_NE(widget, nullptr); }
                void expectBoth(const Widget* a, const Widget* b) { expectMade(a); expectMade(b); }
                TEST(HelperSuite, OnlyChecksExistenceTwice) {
                    expectBoth(make(), make());
                }
                """,
            )
            result = run_script(tmp)
            self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
            self.assertIn("existence-only", result.stdout)

    def test_a_helper_without_assertions_is_not_an_assertion(self):
        with tempfile.TemporaryDirectory() as tmp:
            write(
                os.path.join(tmp, "tests", "test_helper.cpp"),
                """
                #include <gtest/gtest.h>
                void prepare(Widget& widget) { widget.reset(); }
                void expectReady(const Widget& widget);
                TEST(HelperSuite, CallsOnlySetUp) {
                    Widget widget;
                    prepare(widget);
                    expectReady(widget);
                }
                """,
            )
            result = run_script(tmp)
            self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
            self.assertIn("zero assertions", result.stdout)

    def test_catches_tautology(self):
        with tempfile.TemporaryDirectory() as tmp:
            write(
                os.path.join(tmp, "tests", "test_taut.cpp"),
                """
                #include <gtest/gtest.h>
                TEST(TautologySuite, AlwaysTrue) {
                    EXPECT_TRUE(true);
                }
                """,
            )
            result = run_script(tmp)
            self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
            self.assertIn("tautological", result.stdout)


if __name__ == "__main__":
    unittest.main()
