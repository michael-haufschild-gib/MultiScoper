# ADR 017: Ruff is the Python lint and format gate

**Status:** Accepted (2026-11-28)

## Context

The repository carries about 115 Python files: the lint scripts in `scripts/`, their
unit tests in `tests/lint/`, and the e2e suite in `tests/e2e/`. None of it was
linted. A first Ruff run found 986 findings, among them real test defects:
results computed and never asserted (F841), loop variables captured by
deferred lambdas (B023), compound asserts that report the wrong operand
(PT018), and shared fixed paths under `/tmp` (S108).

## Decision

- **Ruff** checks and formats every Python file. `ruff.toml` selects pycodestyle,
  pyflakes, bugbear, pyupgrade, simplify, isort, Ruff-specific, pylint, bandit,
  comprehensions, pie, pytest-style, return and unused-argument rules. Every
  rule is an error; there is no warning tier.
- **Function size** matches the C++ gate: at most 15 branches, 50 statements,
  6 returns and 8 arguments. Long functions are split, not exempted.
- **Pin:** `required-version = "==X.Y.Z"` in `ruff.toml` is the only place the
  version lives. CMake and the pre-commit hook run `uvx ruff@X.Y.Z` (no global
  install), CI installs that version with pip, and any other Ruff refuses to
  run against the config.
- **Gates:** ctest `PythonLint` and `PythonFormatLint` (label `lint`), the
  `python_lint` build target, the pre-commit hook (staged files) and the CI
  Lint Gate.
- **Per-file ignores** cover only what is a test's nature: `assert` and literal
  expected values in tests, fixtures requested for their side effects in
  `tests/e2e`, and pytest style in the unittest-based `tests/lint`.
- The e2e test-quality lint keeps its own allow marker,
  `# e2e-lint: allow - <rationale>`, so it does not collide with Ruff's `noqa`.

## Consequences

- Upgrading Ruff means changing the pin, running `uvx ruff@<new> check .` and
  `format .`, and fixing what the new version finds in the same change.
- A Ruff on PATH at a different version fails the ctest with Ruff's own message;
  install `uv` (preferred) or the pinned Ruff.
