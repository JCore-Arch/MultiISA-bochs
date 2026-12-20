#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
# Portable Linux core CI entrypoint (GitHub Actions, Jenkins, local shell).
#
# Expects the host to provide a C++ toolchain plus X11/SDL2/readline
# development packages.  All artifacts stay under logs/ and tests/.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
JOBS="${JOBS:-2}"

"$ROOT/tools/build_linux.sh" --clean -j "$JOBS"

if [[ ! -x "$ROOT/.venv/bin/pytest" ]]; then
  python3 -m venv "$ROOT/.venv"
  "$ROOT/.venv/bin/pip" install -r "$ROOT/tools/pytests/requirements.txt"
fi

cd "$ROOT"
"$ROOT/.venv/bin/pytest" -q tools/pytests
