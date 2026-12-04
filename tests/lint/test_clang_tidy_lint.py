"""Unit tests for scripts/clang_tidy_lint.py.

A stand-in clang-tidy (a small script) fails any file containing "BAD", reports
the LLVM version in FAKE_TIDY_VERSION and, like the real one, rejects a compile
command that is not exactly one compiler job (one ``-arch``). The tests pin the
lint's contract without a real LLVM install: exit codes, which files are scanned,
the per-file report, the laptop-safe parallelism default, the pinned LLVM major and
universal macOS builds.
"""

from __future__ import annotations

import json
import os
import stat
import subprocess
import sys
import tempfile
import textwrap
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
SCRIPT = os.path.join(REPO_ROOT, "scripts", "clang_tidy_lint.py")

FAKE_TIDY = textwrap.dedent(
    """\
    #!/usr/bin/env python3
    import json
    import os
    import re
    import shlex
    import sys
    if "--version" in sys.argv:
        print("Homebrew LLVM version " + os.environ.get("FAKE_TIDY_VERSION", "23.1.6"))
        sys.exit(0)
    path = sys.argv[-1]
    database_dir = sys.argv[sys.argv.index("-p") + 1]
    with open(os.path.join(database_dir, "compile_commands.json"), encoding="utf-8") as f:
        for entry in json.load(f):
            args = entry.get("arguments") or shlex.split(entry["command"])
            if os.path.realpath(entry["file"]) == os.path.realpath(path) and args.count("-arch") != 1:
                print("error: unable to handle compilation, expected exactly one compiler job")
                sys.exit(1)
    with open(path, encoding="utf-8") as f:
        if "BAD" in f.read():
            print(f"{path}:1:1: error: seeded finding [fake-check,-warnings-as-errors]")
            sys.exit(1)
    # A finding in an included header counts only where the header filter matches it;
    # without --header-filter the real one falls back to .clang-tidy's HeaderFilterRegex.
    header = os.environ.get("FAKE_HEADER_FINDING")
    if header:
        given = [a.split("=", 1)[1] for a in sys.argv if a.startswith("--header-filter=")]
        if re.search(given[0] if given else r"include/.*\\.h$", header):
            print(f"{header}:1:1: error: seeded header finding [fake-check,-warnings-as-errors]")
            sys.exit(1)
    """
)


def write(path: str, content: str) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(content)


class ClangTidyLintTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = self._tmp.name
        write(os.path.join(self.root, "build", "compile_commands.json"), "[]\n")
        write(os.path.join(self.root, "src", "good.cpp"), "int good() { return 0; }\n")
        write(os.path.join(self.root, "src", "bad.cpp"), "int bad() { return 0; } // BAD\n")
        self.tidy = os.path.join(self.root, "fake-clang-tidy")
        write(self.tidy, FAKE_TIDY)
        os.chmod(self.tidy, os.stat(self.tidy).st_mode | stat.S_IEXEC)

    def tearDown(self):
        self._tmp.cleanup()

    def run_lint(self, *scope: str, tidy_version: str = "23.1.6", header_finding: str = ""):
        cmd = [sys.executable, SCRIPT, "--root", self.root, "--build-dir", "build", "--clang-tidy", self.tidy, *scope]
        env = {**os.environ, "FAKE_TIDY_VERSION": tidy_version, "FAKE_HEADER_FINDING": header_finding}
        return subprocess.run(cmd, capture_output=True, text=True, check=False, env=env)

    def test_clean_listed_file_passes(self):
        result = self.run_lint("--files", "src/good.cpp")
        self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)
        self.assertIn("scanned files: 1", result.stdout)
        self.assertIn("PASSED", result.stdout)

    def test_listed_file_with_finding_fails_and_reports_it(self):
        result = self.run_lint("--files", "src/good.cpp", "src/bad.cpp")
        self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
        self.assertIn("FAIL  src/bad.cpp", result.stdout)
        self.assertIn("seeded finding", result.stdout)
        self.assertIn("ok    src/good.cpp", result.stdout)

    def test_directory_scan_finds_every_source(self):
        result = self.run_lint("--paths", "src")
        self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
        self.assertIn("scanned files: 2", result.stdout)

    def test_missing_listed_file_is_a_usage_error_not_a_pass(self):
        result = self.run_lint("--files", "src/deleted.cpp")
        self.assertEqual(result.returncode, 2, msg=result.stdout + result.stderr)
        self.assertIn("src/deleted.cpp", result.stderr)

    def test_runs_two_instances_unless_asked_for_more(self):
        self.assertIn("parallelism: 2", self.run_lint("--files", "src/good.cpp").stdout)
        self.assertIn("parallelism: 4", self.run_lint("--files", "src/good.cpp", "--jobs", "4").stdout)

    def test_a_clang_tidy_of_another_llvm_major_is_a_usage_error_not_a_pass(self):
        # A newer LLVM brings new checks into the wildcard families; running it would
        # change the gate without a code change, so it must not run at all.
        result = self.run_lint("--files", "src/bad.cpp", tidy_version="24.0.1")
        self.assertEqual(result.returncode, 2, msg=result.stdout + result.stderr)
        self.assertIn("pinned to LLVM 23", result.stderr)
        self.assertIn("brew install llvm@23", result.stderr)
        self.assertNotIn("seeded finding", result.stdout, "no file may be linted by the wrong clang-tidy")

    def test_a_universal_macos_build_is_linted_for_one_architecture(self):
        # ci-macos builds arm64;x86_64, so every command carries two -arch flags, which
        # clang-tidy rejects for every file ("expected exactly one compiler job").
        good = os.path.join(self.root, "src", "good.cpp")
        command = f"/usr/bin/clang++ -arch arm64 -arch x86_64 -std=c++20 -o good.o -c {good}"
        database = [{"directory": self.root, "file": good, "command": command}]
        database_path = os.path.join(self.root, "build", "compile_commands.json")
        write(database_path, json.dumps(database))

        result = self.run_lint("--files", "src/good.cpp")

        self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)
        self.assertIn("ok    src/good.cpp", result.stdout)
        with open(database_path, encoding="utf-8") as f:
            self.assertEqual(json.load(f), database, "the build's own database stays as CMake wrote it")

    def test_findings_count_in_the_repositorys_own_headers_only(self):
        # CI keeps the CPM dependencies outside the build tree (CPM_SOURCE_CACHE), where
        # .clang-tidy's exclusion of build/*/_deps does not reach them; several have an
        # include/ directory of their own.
        dependency = os.path.join(self.root, os.pardir, "cpm", "clap", "include", "clap", "clap.h")
        own = os.path.join(os.path.realpath(self.root), "include", "core", "Source.h")

        result = self.run_lint("--files", "src/good.cpp", header_finding=os.path.normpath(dependency))
        self.assertEqual(result.returncode, 0, msg=result.stdout + result.stderr)

        result = self.run_lint("--files", "src/good.cpp", header_finding=own)
        self.assertEqual(result.returncode, 1, msg=result.stdout + result.stderr)
        self.assertIn("seeded header finding", result.stdout)

    def test_reports_the_llvm_major_it_ran(self):
        self.assertIn("(LLVM 23)", self.run_lint("--files", "src/good.cpp").stdout)


if __name__ == "__main__":
    unittest.main()
