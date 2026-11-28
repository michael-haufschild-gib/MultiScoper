#!/usr/bin/env python3
"""
E2E test quality lint for Python pytest files.

Forbids patterns that hide failures instead of fixing them:

  1. @pytest.mark.xfail — disables a test without fixing the bug
  2. @pytest.mark.skip  — disables a test without fixing the bug
  3. pytest.xfail()     — runtime xfail hides broken test setup
  4. pytest.skip()      — runtime skip hides broken test setup
  5. time.sleep()       — arbitrary waits cause flaky tests
  6. a swallowed TimeoutError (`contextlib.suppress(TimeoutError)`, or
     `except TimeoutError:` straight into `pass`/`continue`) — the test
     carries on as if the product had got there
  7. `- wait:` steps in scenarios/*.yaml — fixed waits; a check step is polled
     and an action takes `wait_for`

If a test fails, it fails. No exceptions.

Allowed:
  - @pytest.mark.slow  — categorization, not disabling
  - trailing ``# e2e-lint: allow - <rationale>`` (or ``— <rationale>``) on a
    line — suppresses soft bans only (``time.sleep``, inline ``pytest.skip``,
    inline ``pytest.xfail``) for environmental constraints or polling with no
    predicate. Never suppresses decorator-form ``@pytest.mark.{xfail,skip}``
    or ``marks=pytest.mark.{xfail,skip}`` in parametrize — those disable
    tests outright and are hard-banned. The marker must be trailing and must
    carry a non-empty rationale after the dash.

Exit code 1 on any violation.
"""

from __future__ import annotations

import argparse
import re
import sys
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

FORBIDDEN_DECORATORS = [
    (re.compile(r"^\s*@pytest\.mark\.xfail\b"), "xfail decorator disables the test — fix the bug or delete the test"),
    (re.compile(r"^\s*@pytest\.mark\.skip\b"), "skip decorator disables the test — fix the bug or delete the test"),
    (re.compile(r"^\s*@pytest\.mark\.known_failure\b"), "known_failure is banned — fix the bug or delete the test"),
]

FORBIDDEN_INLINE = [
    (
        re.compile(r"\bpytest\.xfail\s*\("),
        "pytest.xfail() hides broken test setup — fix the test or assert the condition",
    ),
    (re.compile(r"\bpytest\.skip\s*\("), "pytest.skip() hides failures — if a test fails, it fails"),
]

# time.sleep is only forbidden in test files, not in test utilities/infrastructure
FORBIDDEN_IN_TEST_FILES_ONLY = [
    (re.compile(r"\btime\.sleep\s*\("), "time.sleep() causes flaky tests — use condition-based waits (wait_until)"),
]

SWALLOWED_TIMEOUT = (
    re.compile(r"\bsuppress\s*\([^)]*\bTimeoutError\b"),
    "a suppressed TimeoutError carries on as if the product got there — let the wait raise",
)
EXCEPT_TIMEOUT = re.compile(r"^\s*except\s+\(?[^:]*\bTimeoutError\b[^:]*\)?\s*(as\s+\w+\s*)?:\s*$")
SWALLOWING_BODY = re.compile(r"^\s*(pass|continue)\s*(#.*)?$")
SWALLOWED_EXCEPT_REASON = "except TimeoutError: pass/continue hides a wait that never succeeded — let it raise"

SCENARIO_WAIT = re.compile(r"^\s*-\s*wait\s*:")
SCENARIO_WAIT_REASON = "fixed wait step — a check step is polled; give the action a wait_for"

# Inside pytest.param(..., marks=...) — same rules apply
FORBIDDEN_PARAM_MARKS = [
    (
        re.compile(r"marks\s*=\s*pytest\.mark\.xfail\b"),
        "xfail in parametrize disables the case — fix the bug or remove the case",
    ),
    (
        re.compile(r"marks\s*=\s*pytest\.mark\.skip\b"),
        "skip in parametrize disables the case — fix the bug or remove the case",
    ),
    (re.compile(r"marks\s*=\s*pytest\.mark\.known_failure\b"), "known_failure in parametrize is banned"),
]


# Trailing allow marker: must be at end-of-line AND carry a rationale after
# an ASCII hyphen or em dash. It has its own syntax because Ruff owns noqa comments.
# Example:
#   time.sleep(0.5)  # e2e-lint: allow - wait for animation to settle
#   time.sleep(0.5)  # e2e-lint: allow — same with em dash
ALLOW_MARKER = re.compile(r"#\s*e2e-lint:\s*allow\s*[-\u2014]\s*\S.*$")


@dataclass(frozen=True)
class Violation:
    file: str
    line: int
    text: str
    reason: str


def lint_file(path: Path, root: Path) -> list[Violation]:
    """Scan a Python file for forbidden patterns."""
    violations: list[Violation] = []
    relative = str(path.relative_to(root)) if path.is_relative_to(root) else str(path)
    is_test_file = path.name.startswith("test_")

    try:
        lines = path.read_text(encoding="utf-8").splitlines()
    except (OSError, UnicodeDecodeError) as err:
        # An unreadable file is a failure, never a silent pass.
        return [Violation(relative, 0, "", f"cannot read file: {err}")]

    for i, line in enumerate(lines, start=1):
        allowed = bool(ALLOW_MARKER.search(line))

        # Hard bans: decorator-form skip/xfail and parametrize marks. These
        # disable tests silently and are never suppressible.
        for pattern, reason in FORBIDDEN_DECORATORS:
            if pattern.search(line):
                violations.append(Violation(relative, i, line.strip(), reason))

        for pattern, reason in FORBIDDEN_PARAM_MARKS:
            if pattern.search(line):
                violations.append(Violation(relative, i, line.strip(), reason))

        # Soft bans: inline pytest.skip/xfail calls. Suppressible only with a
        # trailing, rationale-bearing allow marker (environmental constraints).
        if not allowed:
            for pattern, reason in FORBIDDEN_INLINE:
                if pattern.search(line):
                    violations.append(Violation(relative, i, line.strip(), reason))

        # Soft bans: time.sleep in test files. Suppressible with the allow marker +
        # rationale for polling with no available predicate.
        if is_test_file and not allowed:
            for pattern, reason in FORBIDDEN_IN_TEST_FILES_ONLY:
                if pattern.search(line):
                    violations.append(Violation(relative, i, line.strip(), reason))

        # Swallowed timeouts, in tests and their infrastructure alike
        if not allowed and SWALLOWED_TIMEOUT[0].search(line):
            violations.append(Violation(relative, i, line.strip(), SWALLOWED_TIMEOUT[1]))
        if not allowed and EXCEPT_TIMEOUT.match(line):
            body = next((b for b in lines[i:] if b.strip()), "")
            if SWALLOWING_BODY.match(body):
                violations.append(Violation(relative, i, line.strip(), SWALLOWED_EXCEPT_REASON))

    return violations


def lint_scenario(path: Path, root: Path) -> list[Violation]:
    """Scan a scenario YAML file for fixed waits."""
    relative = str(path.relative_to(root)) if path.is_relative_to(root) else str(path)
    try:
        lines = path.read_text(encoding="utf-8").splitlines()
    except (OSError, UnicodeDecodeError) as err:
        return [Violation(relative, 0, "", f"cannot read file: {err}")]
    return [
        Violation(relative, i, line.strip(), SCENARIO_WAIT_REASON)
        for i, line in enumerate(lines, start=1)
        if SCENARIO_WAIT.match(line)
    ]


def main(argv: Sequence[str]) -> int:
    parser = argparse.ArgumentParser(description="E2E test quality lint.")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--paths", nargs="+", default=["tests/e2e"])
    parser.add_argument("--files", nargs="*", default=None)
    args = parser.parse_args(argv)

    root = args.root.resolve()
    violations: list[Violation] = []
    scanned = 0

    if args.files:
        files = [Path(f) for f in args.files if f.endswith(".py")]
        scenarios = [Path(f) for f in args.files if f.endswith(".yaml")]
        missing = [str(f) for f in files + scenarios if not f.is_file()]
        if missing:
            print(f"FAILED: listed file(s) not found: {', '.join(missing)}", file=sys.stderr)
            return 2
    else:
        files = []
        scenarios = []
        for rel in args.paths:
            scan_dir = root / rel
            if scan_dir.is_dir():
                files.extend(scan_dir.glob("*.py"))
                scenarios.extend(scan_dir.glob("scenarios/*.yaml"))

    for f in sorted(files):
        scanned += 1
        violations.extend(lint_file(f, root))
    for f in sorted(scenarios):
        scanned += 1
        violations.extend(lint_scenario(f, root))

    print(f"E2E test lint: scanned {scanned} file(s)")

    if violations:
        print(f"\nViolations ({len(violations)}):")
        for v in violations:
            print(f"  {v.file}:{v.line}: {v.reason}")
            print(f"    {v.text}")
        print(f"\nFAILED: {len(violations)} forbidden pattern(s).")
        print("\nTests must either PASS or FAIL. No xfail, no skip decorators, no sleep.")
        print("If a test exposes a production bug, fix the production code.")
        print("If a test is flaky, fix the test to be deterministic.")
        print("If a feature is not implemented, delete the test until it is.")
        return 1

    print("PASSED: no forbidden patterns.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
