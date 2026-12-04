#!/usr/bin/env bash
# Install MultiScoper git hooks.
# Usage: ./scripts/install-hooks.sh

set -euo pipefail

REPO_ROOT="$(git rev-parse --show-toplevel)"
HOOKS_DIR="$REPO_ROOT/.git/hooks"

echo "Installing MultiScoper git hooks..."

# Pre-commit hook: a symlink (as CMake's configure step makes), so edits to
# scripts/pre-commit take effect without reinstalling.
ln -sf "$REPO_ROOT/scripts/pre-commit" "$HOOKS_DIR/pre-commit"
echo "  ✓ pre-commit hook installed (symlink to scripts/pre-commit)"

echo "Done. Hooks are active."
echo ""
echo "To bypass in emergencies: git commit --no-verify"
