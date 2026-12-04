#!/usr/bin/env python3
"""Run clang-tidy over the project and report per-file failures.

Enforces the .clang-tidy configuration at the repository root. The compile
database (``compile_commands.json``) must already exist — configure with
``cmake --preset dev`` first, since CMake only emits it at configure time
(``CMAKE_EXPORT_COMPILE_COMMANDS=ON`` in the base preset).

On macOS, homebrew clang-tidy ships with its own libc++ headers but not the
macOS SDK; we pass ``-isysroot $(xcrun --show-sdk-path)`` so system headers
(e.g. ``TargetConditionals.h``) resolve. On Linux we fall back to the
compile-db's paths.

One implementation serves CI (``Run clang-tidy``), the opt-in ClangTidyLint
ctest and the pre-commit hook (``--files`` with the staged sources and the
sources that include staged headers).

The gate is pinned to one LLVM major (LLVM_MAJOR). .clang-tidy enables whole
check families, so every LLVM release adds checks, and an unpinned clang-tidy
changes the gate without a code change (LLVM 23 brought trailing-comma and
signed-bitwise findings into untouched headers). A clang-tidy of another major
is a usage error; bump LLVM_MAJOR, CI and .clang-tidy together after a full scan.

Parallelism defaults to 2: every clang-tidy instance parses the JUCE headers,
and one instance per core overloads a laptop that is also building. CI passes
``--jobs`` explicitly.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import json
import os
import platform
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

# Findings printed per failing file.
MAX_REPORT_LINES = 60

# The LLVM major whose clang-tidy checks .clang-tidy is tuned to (see the module docstring).
LLVM_MAJOR = 23


def discover_cpp_files(root: Path, paths: list[str]) -> list[Path]:
    out: list[Path] = []
    for rel in paths:
        base = root / rel
        if not base.exists():
            continue
        for p in base.rglob("*.cpp"):
            if not p.is_file():
                continue
            if any(part in {"build", "_deps"} for part in p.parts):
                continue
            out.append(p)
    return sorted(out)


def resolve_listed_files(root: Path, files: list[str]) -> tuple[list[Path], list[str]]:
    """Explicitly listed files (repo-relative or absolute); returns (found, missing)."""
    found: list[Path] = []
    missing: list[str] = []
    for name in files:
        path = Path(name) if Path(name).is_absolute() else root / name
        if path.is_file():
            found.append(path)
        else:
            missing.append(name)
    return sorted(set(found)), missing


def resolve_macos_sysroot() -> str | None:
    # Resolve xcrun to an absolute path so subprocess.run doesn't get a
    # partial executable name (satisfies Ruff S607 and tightens launch
    # hygiene). Missing xcrun is benign — the caller just skips --isysroot.
    xcrun = shutil.which("xcrun")
    if xcrun is None:
        return None
    try:
        # S603 is suppressed because ``xcrun`` is resolved via shutil.which()
        # above and the argument list is a hardcoded literal with shell=False.
        result = subprocess.run(
            [xcrun, "--show-sdk-path"],
            capture_output=True,
            text=True,
            check=True,
        )
        return result.stdout.strip() or None
    except (FileNotFoundError, subprocess.CalledProcessError):
        return None


def header_filter(root: Path, given_root: Path) -> str:
    """The header filter: findings in headers count in this repository's include/ only.

    .clang-tidy's HeaderFilterRegex ('include/.*\\.h$') matches any include/ directory.
    Its ExcludeHeaderFilterRegex keeps out the dependencies CPM fetches into build/*/_deps,
    but not those in a CPM_SOURCE_CACHE elsewhere (CI keeps them in the runner's temp
    directory), and several have include/ directories. The root is matched as given and
    resolved, since the compile database may spell it either way.
    """
    roots = sorted({re.escape(path.as_posix()) for path in (root, given_root)})
    return f"(?:{'|'.join(roots)})/include/.*\\.h$"


def run_one(
    exe: str, build_dir: str, options: list[str], extra_args: list[str], file_path: str
) -> tuple[str, int, str]:
    cmd = [exe, "-p", build_dir, *options, *[a for ea in extra_args for a in ("--extra-arg", ea)], file_path]
    # check=False is intentional: we inspect proc.returncode directly so
    # clang-tidy's normal non-zero "found issues" exit doesn't raise.
    # S603 is suppressed because ``exe`` is resolved via shutil.which() in
    # main() and the argument list uses shell=False.
    proc = subprocess.run(
        cmd,
        check=False,
        capture_output=True,
        text=True,
    )
    return file_path, proc.returncode, proc.stdout + proc.stderr


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--build-dir", required=True, help="CMake build dir containing compile_commands.json")
    scope = parser.add_mutually_exclusive_group()
    scope.add_argument("--paths", nargs="+", default=["src"], help="directories scanned for .cpp files")
    scope.add_argument("--files", nargs="+", help="lint exactly these .cpp files (pre-commit)")
    parser.add_argument(
        "--clang-tidy",
        default=None,
        help=(
            f"clang-tidy executable (LLVM {LLVM_MAJOR}). "
            f"Default: homebrew llvm@{LLVM_MAJOR} on macOS, else `clang-tidy`"
        ),
    )
    parser.add_argument("--jobs", type=int, default=2, help="parallel clang-tidy instances (default 2)")
    return parser.parse_args()


def resolve_clang_tidy(requested: str | None) -> str | None:
    """The clang-tidy to run: the requested one, else homebrew llvm@LLVM_MAJOR on macOS."""
    candidate = requested
    if candidate is None:
        brew = f"/opt/homebrew/opt/llvm@{LLVM_MAJOR}/bin/clang-tidy"
        use_brew = platform.system() == "Darwin" and Path(brew).is_file()
        candidate = brew if use_brew else "clang-tidy"
    return shutil.which(candidate) or (candidate if Path(candidate).is_file() else None)


def llvm_major(exe: str) -> int | None:
    """The LLVM major version an LLVM tool (clang-tidy, clang-format) reports, or None when it reports none."""
    proc = subprocess.run([exe, "--version"], capture_output=True, text=True, check=False)
    match = re.search(r"version (\d+)\.", proc.stdout + proc.stderr)
    return int(match.group(1)) if match else None


def keep_first_arch(args: list[str]) -> list[str]:
    """The compiler arguments with every ``-arch X`` after the first removed."""
    out: list[str] = []
    seen_arch = False
    it = iter(args)
    for arg in it:
        if arg != "-arch":
            out.append(arg)
            continue
        value = next(it, None)
        if not seen_arch and value is not None:
            out.extend([arg, value])
            seen_arch = True
    return out


def single_arch_database(build_dir: str, scratch: Path) -> str:
    """The directory of a compile database clang-tidy can parse.

    clang-tidy needs exactly one compiler job per file. A macOS universal build
    (CMAKE_OSX_ARCHITECTURES "arm64;x86_64", the ci-macos preset) passes two
    ``-arch`` flags, and every file then fails with "expected exactly one compiler
    job". Such entries are linted for their first architecture from a copy written
    to ``scratch``; a single-architecture database is used where it is.
    """
    database = json.loads((Path(build_dir) / "compile_commands.json").read_text(encoding="utf-8"))
    changed = False
    for entry in database:
        if "arguments" in entry:
            args = entry["arguments"]
        elif entry.get("command", "").count("-arch") > 1:
            args = shlex.split(entry["command"])
        else:
            continue
        reduced = keep_first_arch(args)
        if reduced != args:
            entry["arguments"] = reduced
            entry.pop("command", None)
            changed = True
    if not changed:
        return build_dir
    (scratch / "compile_commands.json").write_text(json.dumps(database), encoding="utf-8")
    return str(scratch)


def select_files(root: Path, args: argparse.Namespace) -> list[Path] | str:
    """The files to lint, or the reason there are none (a usage error)."""
    if args.files:
        files, missing = resolve_listed_files(root, args.files)
        if missing:
            return f"listed file(s) not found: {', '.join(missing)}"
        return files
    files = discover_cpp_files(root, args.paths)
    # Exit code 2 (usage error) like the other preconditions; 1 means findings.
    return files or "no .cpp files matched — check --paths / --files."


def run_all(
    exe: str, build_dir: str, options: list[str], extra_args: list[str], files: list[Path], root: Path, jobs: int
):
    """Run clang-tidy over every file; returns [(relative path, output)] for the failures."""
    failures: list[tuple[str, str]] = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        futs = [pool.submit(run_one, exe, build_dir, options, extra_args, str(f)) for f in files]
        for fut in concurrent.futures.as_completed(futs):
            path, rc, output = fut.result()
            rel = os.path.relpath(path, root)
            if rc != 0:
                failures.append((rel, output))
                print(f"  FAIL  {rel}")
            else:
                print(f"  ok    {rel}")
    return failures


def report(failures: list[tuple[str, str]]) -> int:
    print()
    if not failures:
        print("PASSED: clang-tidy clean across all scanned files.")
        return 0
    print(f"FAILED: clang-tidy reported issues in {len(failures)} file(s):")
    for rel, output in failures:
        print(f"\n── {rel} ──")
        # Keep the output bounded so CI logs don't explode.
        print("\n".join(output.splitlines()[:MAX_REPORT_LINES]))
        if output.count("\n") > MAX_REPORT_LINES:
            print(f"  … ({output.count(chr(10))} lines total, truncated)")
    return 1


def fail_usage(message: str) -> int:
    print(f"FAILED: {message}", file=sys.stderr)
    return 2


def main() -> int:
    args = parse_args()
    if args.jobs <= 0:
        return fail_usage(f"--jobs must be a positive integer (got {args.jobs}).")

    root = args.root.resolve()
    build_dir = str((root / args.build_dir).resolve())
    if not (Path(build_dir) / "compile_commands.json").exists():
        return fail_usage(f"compile_commands.json not found in {build_dir}. Configure with: cmake --preset dev")

    exe = resolve_clang_tidy(args.clang_tidy)
    if exe is None:
        return fail_usage(
            f"clang-tidy not found. Install LLVM {LLVM_MAJOR}: brew install llvm@{LLVM_MAJOR} (macOS) / "
            f"apt-get install clang-tidy-{LLVM_MAJOR} (Linux)."
        )
    major = llvm_major(exe)
    if major != LLVM_MAJOR:
        return fail_usage(
            f"{exe} is LLVM {major if major is not None else '(unknown)'}; the gate is pinned to LLVM {LLVM_MAJOR}, "
            f"whose checks .clang-tidy is tuned to. Install it: brew install llvm@{LLVM_MAJOR}, "
            "or bump LLVM_MAJOR, CI and .clang-tidy together after a full scan."
        )

    # macOS: inject -isysroot so system headers (TargetConditionals.h, etc.) resolve.
    extra_args: list[str] = []
    sysroot = resolve_macos_sysroot() if platform.system() == "Darwin" else None
    if sysroot:
        extra_args.extend(["-isysroot", sysroot])

    files = select_files(root, args)
    if isinstance(files, str):
        return fail_usage(files)
    options = [f"--header-filter={header_filter(root, args.root.absolute())}"]

    print("Clang-tidy lint configuration:")
    print(f"  root: {root}")
    print(f"  build-dir: {build_dir}")
    print(f"  clang-tidy: {exe} (LLVM {major})")
    print(f"  extra-args: {extra_args}")
    print(f"  {options[0]}")
    print(f"  scanned files: {len(files)}")
    print(f"  parallelism: {args.jobs}")
    with tempfile.TemporaryDirectory(prefix="clang-tidy-db-") as scratch:
        database_dir = single_arch_database(build_dir, Path(scratch))
        if database_dir != build_dir:
            print("  compile database: universal build, linted for its first architecture")
        return report(run_all(exe, database_dir, options, extra_args, files, root, args.jobs))


if __name__ == "__main__":
    sys.exit(main())
