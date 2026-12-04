#!/usr/bin/env python3
"""ODR lint: a class or inline function name is defined in one translation unit only.

Two translation units (.cpp, .mm) that each define a class of the same qualified
name at namespace scope, outside an anonymous namespace, break the one-definition
rule. The linker keeps one copy of every inline member function, vtable and
typeinfo and says nothing, so code in one file runs the other file's members: a
GoogleTest fixture's SetUp from another test file, a helper with another layout.
The same holds for inline, constexpr and template functions. A plain function
defined twice is a duplicate-symbol link error and needs no lint.

The lint finds every class, struct and union defined at namespace scope, and every
inline, constexpr or template function defined there, and fails when a qualified
name is defined in more than one file. Headers are not scanned: a class defined in
a header is the same definition in every file that includes it. Preprocessor
lines are ignored, so a definition in a disabled #if branch still counts.

Fix a finding by giving the entity internal linkage (wrap it in an anonymous
namespace) or a name of its own.

Exit codes: 0 clean, 1 duplicate definitions found.
"""

from __future__ import annotations

import argparse
import bisect
import re
import sys
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lint_utils import strip_comments_and_strings

TRANSLATION_UNIT_SUFFIXES = {".cpp", ".cc", ".cxx", ".mm"}
EXCLUDED_DIR_NAMES = {"build", ".git", "_deps"}
CLASS_KEYS = {"class", "struct", "union"}
INLINE_KEYS = {"inline", "constexpr", "consteval"}
NOT_A_NAME = {"final", "alignas"}

_TOKEN = re.compile(r"[A-Za-z_]\w*|::|\S")
_DIRECTIVE = re.compile(r"^[ \t]*#(?:[^\n]*\\\n)*[^\n]*", re.MULTILINE)


@dataclass(frozen=True)
class Definition:
    """A namespace-scope definition with external linkage"""

    name: str
    path: str
    line: int


@dataclass
class _Scope:
    kind: str  # "namespace", "anonymous", "linkage" (extern "C"), "class", "other"
    name: str = ""


def _skip_group(tokens: list[str], i: int, open_tok: str, close_tok: str) -> int:
    """Index after the balanced group that opens at tokens[i]"""
    depth = 0
    while i < len(tokens):
        if tokens[i] == open_tok:
            depth += 1
        elif tokens[i] == close_tok:
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    return i


def _strip_prefix(head: list[str]) -> list[str]:
    """The head without leading template<...> clauses and [[attributes]]"""
    i = 0
    while i < len(head):
        if head[i] == "template" and i + 1 < len(head) and head[i + 1] == "<":
            i = _skip_group(head, i + 1, "<", ">")
        elif head[i] == "[" and i + 1 < len(head) and head[i + 1] == "[":
            i = _skip_group(head, i, "[", "]")
        else:
            break
    return head[i:]


def _top_level(tokens: list[str]) -> list[tuple[int, str]]:
    """(index, token) of the tokens outside (), <> and [] groups; a group's opening token counts as outside"""
    out = []
    depth = 0
    for i, tok in enumerate(tokens):
        if tok in {"(", "<", "["}:
            if depth == 0:
                out.append((i, tok))
            depth += 1
        elif tok in {")", ">", "]"} and depth > 0:
            depth -= 1
        elif depth == 0:
            out.append((i, tok))
    return out


def _fuse_operator(tokens: list[str]) -> list[str]:
    """tokens with an operator function's name (operator<<, operator()) fused into one token"""
    if "operator" not in tokens:
        return tokens
    at = tokens.index("operator")
    end = at + 3 if tokens[at + 1 : at + 3] == ["(", ")"] else at + 1
    while end < len(tokens) and tokens[end] != "(":
        end += 1
    return [*tokens[:at], "".join(tokens[at:end]), *tokens[end:]]


def _class_name(segment: list[str]) -> str | None:
    """The defined class's name from the tokens between class-key and base clause.

    None when the tokens are not a class head (a function returning a class type,
    a variable of an elaborated type).
    """
    cleaned: list[str] = []
    i = 0
    while i < len(segment):
        if segment[i] == "[" and i + 1 < len(segment) and segment[i + 1] == "[":
            i = _skip_group(segment, i, "[", "]")
        elif segment[i] == "alignas":
            i = _skip_group(segment, i + 1, "(", ")")
        else:
            cleaned.append(segment[i])
            i += 1
    while cleaned and cleaned[-1] == "final":
        cleaned.pop()
    if not cleaned or any(tok in "()*&=,;" for _, tok in _top_level(cleaned)):
        return None
    # Template arguments of a specialisation stay part of the name.
    end = len(cleaned)
    start = end
    if cleaned[-1] == ">":
        depth = 0
        while start > 0:
            start -= 1
            depth += {">": 1, "<": -1}.get(cleaned[start], 0)
            if depth == 0:
                break
    start -= 1
    while start > 1 and cleaned[start - 1] == "::":
        start -= 2
    if start < 0 or not re.fullmatch(r"[A-Za-z_]\w*", cleaned[start]):
        return None
    return "".join(cleaned[start:end])


def _function_name(head: list[str]) -> str | None:
    """Unqualified name of an inline/constexpr/template function this head defines, if any"""
    templated = head[:1] == ["template"]
    body = _fuse_operator(_strip_prefix(head))
    top = _top_level(body)
    words = {tok for _, tok in top}
    if "static" in words or not (templated or words & INLINE_KEYS):
        return None
    paren = next((i for i, tok in top if tok == "("), None)
    if paren is None or paren == 0 or any(tok == "=" for i, tok in top if i < paren):
        return None
    name = body[paren - 1]
    if paren > 1 and body[paren - 2] == "::":
        return None  # An out-of-line member: unique with its class
    return name if re.fullmatch(r"[A-Za-z_]\w*", name) or name.startswith("operator") else None


def _classify(head: list[str]) -> _Scope:
    """What the { that ends this statement head opens"""
    body = _strip_prefix(head)
    if body[:1] == ["namespace"] or body[:2] == ["inline", "namespace"]:
        names = [tok for tok in body if tok not in {"inline", "namespace", "::"}]
        return _Scope("namespace", "::".join(names)) if names else _Scope("anonymous")
    if body == ["extern"]:
        return _Scope("linkage")
    for key_at, tok in enumerate(body[:2]):
        if tok in CLASS_KEYS and body[:key_at] in ([], ["typedef"]):
            top = _top_level(body[key_at + 1 :])
            colon = next((i for i, t in top if t == ":"), len(body) - key_at - 1)
            name = _class_name(body[key_at + 1 : key_at + 1 + colon])
            if name:
                return _Scope("class", name)
    return _Scope("other")


def definitions(text: str, path: str) -> list[Definition]:
    """Namespace-scope definitions with external linkage in one translation unit"""
    code = _DIRECTIVE.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), strip_comments_and_strings(text))
    line_starts = [0] + [m.end() for m in re.finditer(r"\n", code)]
    found: list[Definition] = []
    stack: list[_Scope] = []
    head: list[str] = []
    head_line = 1
    for match in _TOKEN.finditer(code):
        tok = match.group(0)
        if not head:
            head_line = bisect.bisect_right(line_starts, match.start())
        if tok == "{":
            scope = _classify(head)
            at_namespace_scope = all(s.kind in {"namespace", "anonymous", "linkage"} for s in stack)
            exported = at_namespace_scope and not any(s.kind == "anonymous" for s in stack)
            name = scope.name if scope.kind == "class" else _function_name(head) if scope.kind == "other" else None
            if exported and name:
                prefix = "::".join(s.name for s in stack if s.kind == "namespace")
                found.append(Definition(f"{prefix}::{name}" if prefix else name, path, head_line))
            stack.append(scope)
            head = []
        elif tok == "}":
            if stack:
                stack.pop()
            head = []
        elif tok == ";":
            head = []
        else:
            head.append(tok)
    return found


def translation_units(root: Path, paths: list[str]) -> list[Path]:
    """Every translation unit under the given paths, sorted"""
    units: set[Path] = set()
    for rel in paths:
        base = root / rel
        candidates = [base] if base.is_file() else base.rglob("*")
        for path in candidates:
            if path.suffix in TRANSLATION_UNIT_SUFFIXES and not EXCLUDED_DIR_NAMES & set(path.parts):
                units.add(path)
    return sorted(units)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".", help="Repository root")
    parser.add_argument("--paths", nargs="+", required=True, help="Directories or files to scan, relative to --root")
    args = parser.parse_args(argv)

    root = Path(args.root).resolve()
    by_name: dict[str, list[Definition]] = defaultdict(list)
    units = translation_units(root, args.paths)
    for path in units:
        rel = path.relative_to(root).as_posix()
        for definition in definitions(path.read_text(encoding="utf-8", errors="replace"), rel):
            by_name[definition.name].append(definition)

    duplicates = {name: defs for name, defs in by_name.items() if len({d.path for d in defs}) > 1}
    if not duplicates:
        print(f"ODR lint: OK ({len(units)} translation units, {len(by_name)} external names)")
        return 0
    for name, defs in sorted(duplicates.items()):
        print(f"{name} is defined in {len({d.path for d in defs})} translation units:")
        for d in defs:
            print(f"  {d.path}:{d.line}")
    print(
        f"ODR lint: FAILED ({len(duplicates)} names). The linker keeps one definition of each and "
        "runs it for every file. Put the class or function in an anonymous namespace, or rename it."
    )
    return 1


if __name__ == "__main__":
    sys.exit(main())
