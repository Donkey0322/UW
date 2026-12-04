"""Optional Git provenance for benchmarks run from a checkout or source tar."""

import subprocess
from pathlib import Path

UNAVAILABLE = "unavailable"


def git_metadata(root, *, short=False):
    """Return (commit, porcelain status), or (unavailable, None)."""
    # Do not accidentally attribute an extracted tree to a parent repository.
    if not (Path(root) / ".git").exists():
        return UNAVAILABLE, None
    try:
        revision = ["rev-parse"] + (["--short"] if short else []) + ["HEAD"]
        commit = subprocess.check_output(
            ["git"] + revision, cwd=root, text=True, stderr=subprocess.DEVNULL
        ).strip()
        status = subprocess.check_output(
            ["git", "status", "--porcelain"], cwd=root, text=True, stderr=subprocess.DEVNULL
        )
    except (OSError, subprocess.CalledProcessError):
        return UNAVAILABLE, None
    return commit, status


def git_fields(root):
    commit, status = git_metadata(root)
    return commit, UNAVAILABLE if status is None else int(bool(status.strip()))
