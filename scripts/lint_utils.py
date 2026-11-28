#!/usr/bin/env python3
"""Shared helpers for MultiScoper lint scripts.

The two Python linters in scripts/ (forbidden_patterns_lint.py and
test_quality_lint.py) both need to sanitize C/C++ source by removing
comments and string-literal contents before regex-scanning. A drift
between the two state machines produced subtly different edge cases and
one regression (wrapped raw string literals containing rationale text)
that took hours to track down. The canonical implementation lives here
so any future parser fix lands in both callers simultaneously.
"""

from __future__ import annotations

import re

_RAW_STRING_OPEN = re.compile(r'(?:u8|u|U|L)?R"([^(\\\s]*)\(')
_STRING_PREFIX = re.compile(r"(?:u8|u|U|L)")


def _is_identifier_char(ch: str) -> bool:
    return ch.isalnum() or ch == "_"


def _blank(text: str) -> str:
    """Spaces for every character but newlines, so line offsets survive."""
    return re.sub(r"[^\n]", " ", text)


def _comment_end(content: str, i: int) -> int | None:
    """End of the // or /* */ comment starting at i, or None."""
    if content.startswith("/*", i):
        end = content.find("*/", i + 2)
        return len(content) if end == -1 else end + 2
    if content.startswith("//", i):
        end = content.find("\n", i)
        return len(content) if end == -1 else end
    return None


def _raw_string_end(content: str, i: int) -> int | None:
    """End of the (optionally prefixed) raw string literal R"d(...)d" starting at i, or None."""
    match = _RAW_STRING_OPEN.match(content, i)
    if not match:
        return None
    close = f'){match.group(1)}"'
    end = content.find(close, match.end())
    return len(content) if end == -1 else end + len(close)


def _quoted_end(content: str, i: int, allow_prefix: bool) -> int | None:
    """End of the "..." or '...' literal starting at i, or None.

    With allow_prefix an encoding prefix (u8, u, U, L) may precede the quote.
    An unterminated literal ends at the newline, which stays in the output.
    """
    if content[i] not in "\"'uUL":
        return None
    prefix = _STRING_PREFIX.match(content, i) if allow_prefix else None
    start = prefix.end() if prefix else i
    n = len(content)
    if start >= n or content[start] not in "\"'":
        return None
    quote = content[start]
    j = start + 1
    while j < n:
        ch = content[j]
        if ch == "\\" and j + 1 < n:
            j += 2
            continue
        if ch == quote:
            return j + 1
        if ch == "\n":
            return j
        j += 1
    return j


def strip_comments_and_strings(content: str) -> str:
    """Blank C/C++ comments and string/char literal contents with spaces
    while preserving line offsets (newlines are retained as-is).

    Handles:
      * ``// line comments`` up to the next newline.
      * ``/* block comments */`` — including ones spanning newlines.
      * Regular ``"..."`` and ``'...'`` literals with ``\\`` escapes.
      * Encoding prefixes (``L``, ``u``, ``u8``, ``U``) on both regular
        and raw literals.
      * Raw string literals (``R"delim(...)delim"``) including
        prefixed variants (``LR"..."``, ``u8R"..."`` etc.).

    A character-wise state machine (rather than layered regexes) is
    used because regex approaches are order-sensitive and have
    repeatedly misidentified comments inside string literals and
    vice versa.
    """
    out: list[str] = []
    i = 0
    n = len(content)
    while i < n:
        prev_is_ident = i > 0 and _is_identifier_char(content[i - 1])
        end = _comment_end(content, i)
        if end is None and not prev_is_ident:
            end = _raw_string_end(content, i)
        if end is None:
            end = _quoted_end(content, i, allow_prefix=not prev_is_ident)
        if end is None:
            out.append(content[i])
            i += 1
        else:
            out.append(_blank(content[i:end]))
            i = end
    return "".join(out)


def string_literals(content: str) -> list[str]:
    """The text inside each regular "..." literal, escapes as written.

    Literals inside comments, raw strings and character literals are not
    returned; the scan is the one strip_comments_and_strings() uses.
    """
    found: list[str] = []
    i = 0
    n = len(content)
    while i < n:
        prev_is_ident = i > 0 and _is_identifier_char(content[i - 1])
        end = _comment_end(content, i)
        if end is None and not prev_is_ident:
            end = _raw_string_end(content, i)
        if end is None:
            end = _quoted_end(content, i, allow_prefix=not prev_is_ident)
            if end is not None:
                literal = content[i:end]
                quote = next(k for k, ch in enumerate(literal) if ch in "\"'")
                if literal[quote] == '"' and len(literal) > quote + 1 and literal.endswith('"'):
                    found.append(literal[quote + 1 : -1])
        if end is None:
            i += 1
        else:
            i = end
    return found
