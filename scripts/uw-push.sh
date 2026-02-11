#!/usr/bin/env bash
set -e

# -------------------------
# UW subtree push (final)
# -------------------------

# must be inside a git repository
if ! git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  echo "❌ Not inside a git repository"
  exit 1
fi

ROOT=$(git rev-parse --show-toplevel)

# ⭐ critical fix: use GIT_PREFIX first (support git alias)
if [[ -n "$GIT_PREFIX" ]]; then
  PREFIX="${GIT_PREFIX%/}"
else
  PREFIX=$(git rev-parse --show-prefix | sed 's:/$::')
fi

if [[ -z "$PREFIX" ]]; then
  echo "❌ You are at repo root; no subtree to push"
  exit 1
fi

CONF="$ROOT/subtree-remotes.conf"

if [[ ! -f "$CONF" ]]; then
  echo "❌ Missing subtree-remotes.conf at repo root"
  exit 1
fi

# find the exact matching prefix in the configuration file
LINE=$(grep -E "^$PREFIX=" "$CONF" || true)

if [[ -z "$LINE" ]]; then
  echo "❌ No remote mapping found for prefix: $PREFIX"
  exit 1
fi

REMOTE_SPEC=${LINE#*=}
REMOTE=${REMOTE_SPEC%%:*}

if [[ "$REMOTE_SPEC" == *:* ]]; then
  BRANCH=${REMOTE_SPEC#*:}
else
  BRANCH="main"
fi

# safety checks
if ! git remote get-url "$REMOTE" >/dev/null 2>&1; then
  echo "❌ Remote '$REMOTE' not found"
  exit 1
fi

echo "========================================"
echo " UW subtree push"
echo " Repo   : $ROOT"
echo " Prefix : $PREFIX"
echo " Remote : $REMOTE"
echo " Branch : $BRANCH"
echo "========================================"

read -p "👉 Push this subtree? (y/N): " CONFIRM
if [[ "$CONFIRM" != "y" && "$CONFIRM" != "Y" ]]; then
  echo "❌ Aborted"
  exit 1
fi

git subtree push \
  --prefix="$PREFIX" \
  "$REMOTE" \
  "$BRANCH"

echo "✅ Pushed '$PREFIX' → '$REMOTE ($BRANCH)'"
