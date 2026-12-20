#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
# Build the Linux native bochs binary with autotools.
#
# Usage:
#   tools/build_linux.sh [--clean] [-j N]
#
# All build logs go to logs/.  The build tree is build-linux/ (git-ignored).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build-linux"
LOGS="$ROOT/logs"
STAMP="$(date +%Y%m%d-%H%M%S)"
JOBS="${BOCHS_JOBS:-$(nproc)}"
CLEAN=0

while (($#)); do
  case "$1" in
    --clean) CLEAN=1; shift ;;
    -j) JOBS="$2"; shift 2 ;;
    -j*) JOBS="${1#-j}"; shift ;;
    -h|--help)
      sed -n '4,9p' "$0"
      exit 0
      ;;
    *)
      echo "unknown option: $1" >&2
      exit 2
      ;;
  esac
done

mkdir -p "$LOGS"

if ((CLEAN)); then
  # A plain "make clean" does not recurse into all upstream subdirectories
  # (cpu/cpudb, cpu/avx, ...).  Remove the build tree so configure changes
  # cannot reuse objects compiled with a different feature set.
  rm -rf "$BUILD"
fi
mkdir -p "$BUILD"

CONFIGURE_LOG="$LOGS/build-linux-configure-$STAMP.log"
BUILD_LOG="$LOGS/build-linux-make-$STAMP.log"

echo "configure log: $CONFIGURE_LOG"
(
  cd "$BUILD"
  bash "$ROOT/bochs-3.1/configure" \
    --enable-x86-64 \
    --enable-debugger \
    --disable-debugger-gui \
    --enable-gen-insn-tables \
    --enable-avx \
    --enable-evex \
    --enable-svm \
    --enable-vmx=2 \
    --with-x11 \
    --with-sdl2 \
    --with-nogui \
    --disable-docbook
) >"$CONFIGURE_LOG" 2>&1

echo "build log:     $BUILD_LOG"
(cd "$BUILD" && make -j"$JOBS") >"$BUILD_LOG" 2>&1

if [[ -x "$BUILD/bochs" ]]; then
  echo "built:         $BUILD/bochs"
else
  echo "error: build finished without $BUILD/bochs" >&2
  tail -40 "$BUILD_LOG" >&2
  exit 1
fi
