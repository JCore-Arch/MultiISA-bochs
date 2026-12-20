#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
# Run the Linux headless pytest suite and keep the transcript under logs/.
#
# Usage:
#   tools/run_linux_tests.sh [pytest args...]
#   tools/run_linux_tests.sh --run-linux-boot
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LOGS="$ROOT/logs"
STAMP="$(date +%Y%m%d-%H%M%S)"
LOG="$LOGS/pytest-$STAMP.log"
mkdir -p "$LOGS"

if [[ -x "$ROOT/.venv/bin/pytest" ]]; then
  PYTEST=("$ROOT/.venv/bin/pytest")
elif command -v pytest >/dev/null 2>&1; then
  PYTEST=(pytest)
else
  echo "pytest not found. Create a venv and install requirements:" >&2
  echo "  python3 -m venv .venv" >&2
  echo "  .venv/bin/pip install -r tools/pytests/requirements.txt" >&2
  exit 2
fi

echo "transcript: $LOG"
set +e
"${PYTEST[@]}" -q "$ROOT/tools/pytests" "$@" 2>&1 | tee "$LOG"
rc=${PIPESTATUS[0]}
set -e
exit "$rc"
