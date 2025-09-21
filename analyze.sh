#!/usr/bin/env bash
set -euo pipefail

REPO_URL="https://git.doit.wisc.edu/cdis/cs/courses/cs544/misc/calculator.git"
MODEL="gemma3:1b"
WORKDIR="$(mktemp -d)"
LOGFILE="$WORKDIR/ollama.log"

cleanup() {
  if [[ -n "${SERVER_PID:-}" ]] && ps -p "$SERVER_PID" > /dev/null 2>&1; then
    kill "$SERVER_PID" || true
    wait "$SERVER_PID" 2>/dev/null || true
  fi
  rm -rf "$WORKDIR"
}
trap cleanup EXIT

git clone --quiet "$REPO_URL" "$WORKDIR/repo"
cd "$WORKDIR/repo"
git fetch --all
git rev-parse --verify origin/main >/dev/null
git rev-parse --verify origin/fix  >/dev/null

PROMPT_FILE="$WORKDIR/prompt.txt"
echo "Summarize the following code diff:" > "$PROMPT_FILE"
echo "" >> "$PROMPT_FILE"
git diff origin/main..origin/fix >> "$PROMPT_FILE"

OLLAMA_HOST="127.0.0.1:11434" ollama serve &> "$LOGFILE" &
SERVER_PID=$!

until curl -fsS "http://127.0.0.1:11434/api/tags" >/dev/null 2>&1; do
  echo "Waiting for Ollama to be ready...";
  sleep 2;
done

cat "$PROMPT_FILE" | ollama run "$MODEL" > "$WORKDIR/summary.txt"

echo "=== Summary (English) ==="
cat "$WORKDIR/summary.txt"
