#!/usr/bin/env python3
"""
Element ID registry lint for docs/test-element-ids.md.

Every ID the registry documents must be one the plugin can register: its text
must come from ID-shaped string literals in include/ and src/. Test IDs are
written there either whole ("sidebar_options_tooltipsToggle") or as a parent
ID followed by suffixes that start with an underscore (testId + "_hex"); a
{placeholder} in the doc stands for the part computed at run time (an index,
an oscillator ID). A documented ID nothing in the code can build is stale and
sends test authors after elements that do not exist.

Exit code 1 on any violation.
"""

from __future__ import annotations

import argparse
import re
import sys
from collections.abc import Iterator, Sequence
from pathlib import Path

from lint_utils import string_literals

EXCLUDED_DIR_NAMES = {"build", ".git", ".serena", ".claude", "_deps"}
EXTENSIONS = {".cpp", ".h", ".mm"}
DEFAULT_PATHS = ("include", "src")
DEFAULT_DOC = "docs/test-element-ids.md"

# A registry row: | `id` | ... |
ROW_RE = re.compile(r"^\|\s*`([^`]+)`\s*\|")
# A string literal holding nothing but ID characters
ID_LITERAL_RE = re.compile(r"[A-Za-z0-9_]{2,}")
PLACEHOLDER_RE = re.compile(r"\{[^{}]+\}")


def iter_source_files(root: Path, scan_paths: Sequence[str]) -> Iterator[Path]:
    for relative in scan_paths:
        start = (root / relative).resolve()
        if not start.exists():
            continue
        for path in start.rglob("*"):
            if path.is_file() and path.suffix in EXTENSIONS and not EXCLUDED_DIR_NAMES.intersection(path.parts):
                yield path


def collect_literals(root: Path, scan_paths: Sequence[str]) -> set[str]:
    literals: set[str] = set()
    for path in iter_source_files(root, scan_paths):
        text = path.read_text(encoding="utf-8", errors="ignore")
        literals.update(s for s in string_literals(text) if ID_LITERAL_RE.fullmatch(s))
    return literals


def documented_ids(doc: Path) -> list[tuple[int, str]]:
    found: list[tuple[int, str]] = []
    for line_no, line in enumerate(doc.read_text(encoding="utf-8").splitlines(), start=1):
        match = ROW_RE.match(line.strip())
        if match:
            found.append((line_no, match.group(1)))
    return found


def buildable(chunk: str, literals: set[str], starts_id: bool) -> bool:
    """Whether chunk is a literal followed by "_suffix" literals.

    A chunk after a {placeholder} continues an ID, so all its pieces are suffixes.
    """
    # reachable[i]: chunk[:i] can be built
    reachable = [False] * (len(chunk) + 1)
    reachable[0] = True
    for start in range(len(chunk)):
        if not reachable[start]:
            continue
        # An ID opens with a whole literal; every piece after it is an "_suffix"
        is_suffix = start > 0 or not starts_id
        for end in range(start + 2, len(chunk) + 1):
            piece = chunk[start:end]
            if piece in literals and piece.startswith("_") == is_suffix:
                reachable[end] = True
    return reachable[len(chunk)]


def check_id(element_id: str, literals: set[str]) -> bool:
    chunks = PLACEHOLDER_RE.split(element_id)
    return all(buildable(chunk, literals, starts_id=index == 0) for index, chunk in enumerate(chunks) if chunk) and any(
        chunks
    )


def parse_args(argv: Sequence[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Check that every documented test element ID exists in code.")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1], help="Repository root.")
    parser.add_argument("--doc", default=DEFAULT_DOC, help="Registry document, relative to the root.")
    parser.add_argument("--paths", nargs="+", default=list(DEFAULT_PATHS), help="Source directories to scan.")
    return parser.parse_args(argv)


def main(argv: Sequence[str]) -> int:
    args = parse_args(argv)
    root = args.root.resolve()
    doc = root / args.doc

    print("Element ID doc lint configuration:")
    print(f"  root: {root}")
    print(f"  doc: {args.doc}")
    print(f"  paths: {', '.join(args.paths)}")

    if not doc.is_file():
        print(f"\nFAILED: {args.doc} not found.")
        return 1

    ids = documented_ids(doc)
    literals = collect_literals(root, args.paths)
    print(f"  documented IDs: {len(ids)}")

    if not ids:
        print(f"\nFAILED: no | `id` | rows found in {args.doc}; was the table format changed?")
        return 1

    violations: list[str] = []
    first_row: dict[str, int] = {}
    for line_no, element_id in ids:
        if element_id in first_row:
            violations.append(
                f"  {args.doc}:{line_no}: `{element_id}` is also documented on line {first_row[element_id]}"
            )
            continue
        first_row[element_id] = line_no
        if not check_id(element_id, literals):
            violations.append(f"  {args.doc}:{line_no}: `{element_id}` is built by no string literal in the code")

    if violations:
        print(f"\nStale element IDs ({len(violations)}):")
        print("\n".join(violations))
        print(f"\nFAILED: {len(violations)} documented ID(s) the plugin never registers.")
        print("\nDocument the ID the code registers, or remove the row.")
        return 1

    print("\nPASSED: every documented element ID is registered by the code.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
