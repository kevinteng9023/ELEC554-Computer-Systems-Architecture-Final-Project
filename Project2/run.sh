#!/usr/bin/env bash
# Always resolve paths relative to this release, even from a different shell directory.
set -euo pipefail
cd -- "$(dirname -- "$0")"
if ! command -v python3 >/dev/null; then
    echo "Install python3 as described in README.md." >&2
    exit 2
fi
export PYTHONDONTWRITEBYTECODE=1
exec python3 -u scripts/verify.py "$@"
