#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
# Build the minimal ARM64 login initramfs used by the Bochs login test.
# Sources live in tools/arm64-login/, all build intermediates go to tests/.
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/tests/arm64-login-build"
mkdir -p "$OUT"
aarch64-linux-gnu-gcc -static -O2 -ffreestanding -fno-builtin \
  -fno-stack-protector -fno-pie -no-pie -nostdlib -Wl,-e,_start \
  -o "$OUT/init" "$ROOT/tools/arm64-login/init.c"
python3 "$ROOT/tools/arm64-login/mkcpio.py" \
  "$OUT/arm64-login.cpio" "$OUT/init"
ls -l "$OUT/arm64-login.cpio" "$OUT/init"
