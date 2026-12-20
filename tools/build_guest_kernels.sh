#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
#
# Reproducible, host-trace-free builder for the LoongArch64 and LinxISA guest
# kernel payloads used by the Bochs virt machines.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SRC_DIR="$ROOT/tools/guest-kernels"
OUT_DIR="${GUEST_KERNELS_OUT:-$ROOT/build-linux/guest-kernels}"
DIST_DIR="${GUEST_KERNELS_DIST:-$ROOT/dist}"
VERSION="$(tr -d ' \r\n' < "$ROOT/VERSION" 2>/dev/null || echo 0.7.0)"
VERSION="${VERSION#v}"
RELEASE_NAME="multiisa-guest-kernels-v${VERSION}"
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)}"
LOONGARCH_CROSS_COMPILE="${LOONGARCH_CROSS_COMPILE:-loongarch64-linux-gnu-}"
LINUX_LOONGARCH_SRC="${LINUX_LOONGARCH_SRC:-$ROOT/build-linux/linux-loongarch}"
LINUX_LINX_SRC="${LINUX_LINX_SRC:-$ROOT/build-linux/linux-linx}"
LINUX_LINX_CONFIG="${LINUX_LINX_CONFIG:-}"
LINX_PTO_PATCH="$SRC_DIR/linx/linx-pto-0.58.6.patch"

export KBUILD_BUILD_USER=builder
export KBUILD_BUILD_HOST=multiisa
export KBUILD_BUILD_TIMESTAMP="${KBUILD_BUILD_TIMESTAMP:-Thu Jan  1 00:00:00 UTC 2026}"
export SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-1767225600}"
export LC_ALL=C TZ=UTC

die() { echo "build_guest_kernels: $*" >&2; exit 1; }

resolve_linx_toolchain() {
  local host_path_fallback=0
  if [ -z "${LINX_LLVM_BIN:-}" ]; then
    local clang_bin=""
    if command -v clang >/dev/null 2>&1; then
      clang_bin="$(command -v clang)"
    fi
    [ -n "$clang_bin" ] || die "LinxISA LLVM toolchain not found: set LINX_LLVM_BIN or put clang in PATH"
    LINX_LLVM_BIN="$(cd "$(dirname "$clang_bin")" && pwd)"
    host_path_fallback=1
  fi
  [ -d "$LINX_LLVM_BIN" ] || die "LINX_LLVM_BIN is not a directory: $LINX_LLVM_BIN"
  if [ -z "${LINX_CLANG:-}" ]; then
    local wrapper
    wrapper="$(find "$LINX_LLVM_BIN" -maxdepth 1 -type f -name 'linx64*-clang' -perm -u+x | sort | head -n1)"
    if [ -n "$wrapper" ]; then
      LINX_CLANG="$wrapper"
    elif [ -x "$LINX_LLVM_BIN/clang" ]; then
      LINX_CLANG="$LINX_LLVM_BIN/clang"
    else
      LINX_CLANG="$(command -v clang 2>/dev/null || true)"
      [ -n "$LINX_CLANG" ] || die "clang not found in $LINX_LLVM_BIN or PATH"
      host_path_fallback=1
    fi
  fi
  [ -x "$LINX_CLANG" ] || die "LinxISA compiler not found: $LINX_CLANG"
  if [ "$host_path_fallback" = 1 ]; then
    "$LINX_CLANG" --target=linx64-unknown-linux-gnu -x c -S -o /dev/null - </dev/null >/dev/null 2>&1 \
      || die "LinxISA LLVM toolchain required (host clang does not support target linx64-unknown-linux-gnu); set LINX_LLVM_BIN"
  fi
  [ -x "$LINX_LLVM_BIN/llvm-strip" ] || die "llvm-strip not found in $LINX_LLVM_BIN"
}

package_kernel_sources() {
  local src="$1" dest="$2"
  [ -d "$src" ] || die "kernel source tree not found: $src"
  mkdir -p "$dest"
  tar -C "$src" \
    --exclude='.git' --exclude='*.o' --exclude='*.a' --exclude='*.ko' \
    --exclude='*.mod' --exclude='*.mod.c' --exclude='*.cmd' \
    --exclude='.tmp_*' --exclude='.tmp_versions' --exclude='*.dtb' \
    --exclude='vmlinux' --exclude='System.map' --exclude='modules.order' \
    --exclude='Module.symvers' --exclude='usr/bochs_initramfs.cpio' \
    -cf - . | tar -C "$dest" -xf -
}

usage() {
  cat <<'EOF'
Usage: tools/build_guest_kernels.sh <command>

Commands:
  loongarch        build LoongArch64 vmlinux + built-in bochs.dtb/initramfs
  linx             build LinxISA vmlinux, patched login init and initramfs
  all              run loongarch and linx
  verify-clean     scan artifacts for host/user/path leaks (optional path)
  package-release  create dist/multiisa-guest-kernels-v0.7.0-{bin,gpl-sources}.tar.xz

Environment:
  LINUX_LOONGARCH_SRC  LoongArch Linux source (default build-linux/linux-loongarch)
  LINUX_LINX_SRC       LinxISA Linux source (default build-linux/linux-linx)
  LINX_LLVM_BIN        directory containing LLVM tools (clang, ld.lld, llvm-strip)
  LINX_CLANG           LinxISA clang command (optional; defaults to LINX_LLVM_BIN)
  GUEST_KERNELS_OUT    staging output directory (default build-linux/guest-kernels)
  GUEST_KERNELS_DIST   release output directory (default dist)
EOF
}

cmd_loongarch() {
  local out="$OUT_DIR/loongarch" kout="$OUT_DIR/.kout-loongarch" src="$LINUX_LOONGARCH_SRC"
  local cc="${LOONGARCH_CROSS_COMPILE}gcc"
  mkdir -p "$out"
  command -v "$cc" >/dev/null 2>&1 || die "missing compiler: $cc"
  "$cc" -static -O2 -ffreestanding -fno-builtin -fno-stack-protector \
    -fno-pie -no-pie -nostdlib -Wl,-e,_start \
    -o "$out/init" "$SRC_DIR/loongarch/init.c"
  python3 "$SRC_DIR/linx/mkcpio.py" --init "$out/init" \
    --output "$out/initramfs.cpio"

  [ -d "$src" ] || die "LoongArch Linux source not found: $src (set LINUX_LOONGARCH_SRC)"
  cp "$SRC_DIR/loongarch/bochs.dts" "$src/arch/loongarch/boot/dts/bochs.dts"
  local dts_mk="$src/arch/loongarch/boot/dts/Makefile"
  grep -q 'bochs\.dtb' "$dts_mk" || printf '\ndtb-y += bochs.dtb\n' >> "$dts_mk"
  mkdir -p "$src/usr" "$kout"
  cp "$out/initramfs.cpio" "$src/usr/bochs_initramfs.cpio"

  make -C "$src" ARCH=loongarch CROSS_COMPILE="$LOONGARCH_CROSS_COMPILE" \
    O="$kout" tinyconfig
  printf 'CONFIG_INITRAMFS_SOURCE="usr/bochs_initramfs.cpio"\nCONFIG_INITRAMFS_COMPRESSION_NONE=y\n' \
    > "$kout/bochs-initramfs.config"
  "$src/scripts/kconfig/merge_config.sh" -m -O "$kout" "$kout/.config" \
    "$SRC_DIR/loongarch/bochs_la64.config" "$kout/bochs-initramfs.config" >/dev/null
  make -C "$src" ARCH=loongarch CROSS_COMPILE="$LOONGARCH_CROSS_COMPILE" \
    O="$kout" olddefconfig
  make -C "$src" ARCH=loongarch CROSS_COMPILE="$LOONGARCH_CROSS_COMPILE" \
    O="$kout" -j"$JOBS" vmlinux
  cp "$kout/vmlinux" "$out/vmlinux"
  [ -f "$kout/arch/loongarch/boot/dts/bochs.dtb" ] && \
    cp "$kout/arch/loongarch/boot/dts/bochs.dtb" "$out/bochs.dtb"
  rm -f "$src/usr/bochs_initramfs.cpio"
  printf 'version=%s\narch=loongarch64\nbuilder=%s\nhost=%s\ntimestamp=%s\n' \
    "$VERSION" "$KBUILD_BUILD_USER" "$KBUILD_BUILD_HOST" "$KBUILD_BUILD_TIMESTAMP" \
    > "$out/build-info.txt"
  echo "built $out/vmlinux"
}

cmd_linx() {
  local out="$OUT_DIR/linx" kout="$OUT_DIR/.kout-linx" src="$LINUX_LINX_SRC"
  resolve_linx_toolchain
  mkdir -p "$out"
  "$LINX_CLANG" --target=linx64-unknown-linux-gnu -fintegrated-as \
    -static -fno-pie -nostdlib -fno-builtin -fno-stack-protector -O2 -g0 \
    -Wl,-e,_start -Wl,--build-id=none \
    -o "$out/linxinit" "$SRC_DIR/linx/init.c" "$SRC_DIR/linx/linx_sc8.c"
  "$LINX_LLVM_BIN/llvm-strip" --strip-all "$out/linxinit" 2>/dev/null || true
  python3 "$SRC_DIR/linx/patch_pto_note.py" "$out/linxinit"
  python3 "$SRC_DIR/linx/mkcpio.py" --init "$out/linxinit" \
    --output "$out/linx-initramfs-login.cpio"

  [ -d "$src" ] || die "LinxISA Linux source not found: $src (set LINUX_LINX_SRC)"
  if ! grep -q 'pto-isa-0.58.6' "$src/fs/binfmt_elf.c"; then
    if git -C "$src" apply --check "$LINX_PTO_PATCH" >/dev/null 2>&1; then
      git -C "$src" apply "$LINX_PTO_PATCH"
    else
      (cd "$src" && patch -p1 < "$LINX_PTO_PATCH")
    fi
  fi
  mkdir -p "$src/usr" "$kout"
  cp "$out/linx-initramfs-login.cpio" "$src/usr/bochs_initramfs.cpio"
  local make_args=(
    "ARCH=linx"
    "LLVM=$LINX_LLVM_BIN/"
    "CC=$LINX_CLANG --target=linx64-unknown-linux-gnu -fintegrated-as"
    "KALLSYMS_EXTRA_PASS=128"
    "O=$kout"
  )
  if [ -n "$LINUX_LINX_CONFIG" ] && [ -f "$LINUX_LINX_CONFIG" ]; then
    cp "$LINUX_LINX_CONFIG" "$kout/.config"
    PATH="$LINX_LLVM_BIN:$PATH" make -C "$src" "${make_args[@]}" olddefconfig
  else
    PATH="$LINX_LLVM_BIN:$PATH" make -C "$src" "${make_args[@]}" defconfig
  fi
  printf 'CONFIG_INITRAMFS_SOURCE="usr/bochs_initramfs.cpio"\nCONFIG_INITRAMFS_COMPRESSION_NONE=y\n' \
    > "$kout/bochs-initramfs.config"
  "$src/scripts/kconfig/merge_config.sh" -m -O "$kout" "$kout/.config" \
    "$kout/bochs-initramfs.config" >/dev/null
  if grep -q '^CONFIG_LOCALVERSION_AUTO=y' "$kout/.config"; then
    sed -i 's/^CONFIG_LOCALVERSION_AUTO=y/# CONFIG_LOCALVERSION_AUTO is not set/' "$kout/.config"
  elif ! grep -q '^# CONFIG_LOCALVERSION_AUTO is not set' "$kout/.config"; then
    printf '# CONFIG_LOCALVERSION_AUTO is not set\n' >> "$kout/.config"
  fi
  PATH="$LINX_LLVM_BIN:$PATH" make -C "$src" "${make_args[@]}" olddefconfig
  PATH="$LINX_LLVM_BIN:$PATH" make -C "$src" "${make_args[@]}" \
    -j"$JOBS" vmlinux
  cp "$kout/vmlinux" "$out/vmlinux"
  rm -f "$src/usr/bochs_initramfs.cpio"
  printf 'version=%s\narch=linxisa\nbuilder=%s\nhost=%s\ntimestamp=%s\n' \
    "$VERSION" "$KBUILD_BUILD_USER" "$KBUILD_BUILD_HOST" "$KBUILD_BUILD_TIMESTAMP" \
    > "$out/build-info.txt"
  echo "built $out/vmlinux and $out/linx-initramfs-login.cpio"
}

cmd_verify_clean() {
  local target="${1:-}"
  if [ -z "$target" ]; then
    if [ ! -d "$OUT_DIR" ]; then
      echo "verify-clean: no artifacts under $OUT_DIR"
      return 0
    fi
    target="$OUT_DIR"
  fi
  [ -e "$target" ] || die "verify-clean target not found: $target"
  python3 - "$target" "$ROOT" <<'PY'
import getpass, os, re, socket, sys, zlib

target, repo = sys.argv[1], os.path.realpath(sys.argv[2])
generic = {"root", "builder", "multiisa", "localhost", "unknown", "(none)"}
needles = {repo}

def add_needle(val):
    if not val or len(val) < 3 or val.lower() in generic:
        return
    if len(val) >= 5 or "/" in val or "\\" in val:
        needles.add(val)
    else:
        for pat in (f"/{val}/", f"\\{val}\\", f"{val}@", f"@{val}", f"={val}\n"):
            needles.add(pat)

for var in ("HOME", "USER", "LOGNAME"):
    add_needle(os.environ.get(var, ""))
for val in (os.path.expanduser("~"), getpass.getuser(), socket.gethostname()):
    add_needle(val)
needles = sorted(n for n in needles if n)

paths = []
if os.path.isfile(target):
    paths = [target]
else:
    for dp, dn, fn in os.walk(target):
        dn[:] = sorted(d for d in dn if not d.startswith(".kout-"))
        for name in sorted(fn):
            paths.append(os.path.join(dp, name))

bad = []
scanned = 0
for path in paths:
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError:
        continue
    scanned += 1
    for needle in needles:
        if needle.encode() in data:
            bad.append("%s: contains host string %r" % (path, needle))
    if b"IKCFG_ST" in data:
        start = data.find(b"IKCFG_ST") + len(b"IKCFG_ST")
        end = data.find(b"IKCFG_ED", start)
        blob = data[start:end if end >= 0 else len(data)]
        gz = blob.find(b"\x1f\x8b\x08")
        cfg = None
        if gz >= 0:
            try:
                cfg = zlib.decompressobj(16 + zlib.MAX_WBITS).decompress(blob[gz:])
            except Exception:
                cfg = None
        elif end >= 0:
            cfg = blob.strip(b"\0")
        if cfg is None:
            bad.append("%s: malformed embedded kernel config" % path)
            continue
        text = cfg.decode("utf-8", "replace")
        for needle in needles:
            if needle in text:
                bad.append("%s: embedded config contains host string %r" % (path, needle))
        for line in text.splitlines():
            if line.startswith("CONFIG_INITRAMFS_SOURCE="):
                val = line.split("=", 1)[1].strip().strip('"')
                if val.startswith("/") or ".." in val.split("/"):
                    bad.append("%s: embedded config leaks path %r" % (path, val))
            if re.match(r"CONFIG_LOCALVERSION_AUTO=y$", line):
                bad.append("%s: CONFIG_LOCALVERSION_AUTO=y leaks build host" % path)

for msg in bad:
    print("verify-clean: " + msg, file=sys.stderr)
if bad:
    sys.exit(1)
print("verify-clean: %d file(s) clean under %s" % (scanned, target))
PY
}

cmd_package_release() {
  [ -d "$OUT_DIR" ] || die "no build output: $OUT_DIR (run build first)"
  cmd_verify_clean "$OUT_DIR"
  local stage="$DIST_DIR/.stage-$RELEASE_NAME"
  local bin="$stage/$RELEASE_NAME/bin"
  local srcpkg="$stage/$RELEASE_NAME/src"
  rm -rf "$stage"
  mkdir -p "$bin" "$srcpkg" "$DIST_DIR"
  local found=0
  while IFS= read -r -d '' f; do
    local rel="${f#$OUT_DIR/}"
    case "$rel" in
      .kout-*/*) continue ;;
    esac
    mkdir -p "$bin/$(dirname "$rel")"
    cp "$f" "$bin/$rel"
    found=1
  done < <(find "$OUT_DIR" -type f -print0)
  [ "$found" = 1 ] || die "no artifacts under $OUT_DIR"
  [ -f "$bin/loongarch/vmlinux" ] || die "missing loongarch/vmlinux"
  [ -f "$bin/linx/vmlinux" ] || die "missing linx/vmlinux"
  (cd "$bin" && find . -type f ! -name SHA256SUMS | sort | \
    xargs sha256sum > SHA256SUMS)

  mkdir -p "$srcpkg/tools/guest-kernels/linx" "$srcpkg/tools/guest-kernels/loongarch" \
    "$srcpkg/tools/riscv-login"
  cp -R "$SRC_DIR/." "$srcpkg/tools/guest-kernels/"
  cp "$ROOT/tools/build_guest_kernels.sh" "$ROOT/tools/prepare_boot_images.sh" \
    "$srcpkg/tools/"
  cp "$ROOT/tools/riscv-login/init.c" "$srcpkg/tools/riscv-login/"
  cp "$ROOT/VERSION" "$srcpkg/"
  mkdir -p "$srcpkg/config"
  [ -f "$OUT_DIR/.kout-loongarch/.config" ] || die "missing $OUT_DIR/.kout-loongarch/.config"
  [ -f "$OUT_DIR/.kout-linx/.config" ] || die "missing $OUT_DIR/.kout-linx/.config"
  cp "$OUT_DIR/.kout-loongarch/.config" "$srcpkg/config/.kout-loongarch.config"
  cp "$OUT_DIR/.kout-linx/.config" "$srcpkg/config/.kout-linx.config"
  package_kernel_sources "$LINUX_LOONGARCH_SRC" "$srcpkg/linux/loongarch"
  package_kernel_sources "$LINUX_LINX_SRC" "$srcpkg/linux/linx"
  cat > "$srcpkg/README.gpl" <<EOF
Corresponding sources for $RELEASE_NAME.

This archive contains the build recipes, kernel config fragments, compiled
kernel .config files, device tree sources, ELF PTO note patcher, initramfs
tooling and guest init sources, together with the complete upstream Linux
kernel source trees (linux/loongarch and linux/linx) used to produce the
binaries in $RELEASE_NAME-bin.tar.xz.  The Linux kernel and LinxISA Linux
kernel are GPL-2.0-only; the applied patch is
tools/guest-kernels/linx/linx-pto-0.58.6.patch.
EOF

  local tar_opts=(--sort=name --mtime="@$SOURCE_DATE_EPOCH" --owner=0 --group=0 --numeric-owner)
  XZ_OPT="${XZ_OPT:--9e}" tar "${tar_opts[@]}" -C "$stage" -cJf \
    "$DIST_DIR/$RELEASE_NAME-bin.tar.xz" "$RELEASE_NAME/bin"
  XZ_OPT="${XZ_OPT:--9e}" tar "${tar_opts[@]}" -C "$stage" -cJf \
    "$DIST_DIR/$RELEASE_NAME-gpl-sources.tar.xz" "$RELEASE_NAME/src"
  rm -rf "$stage"
  echo "packaged $DIST_DIR/$RELEASE_NAME-bin.tar.xz"
  echo "packaged $DIST_DIR/$RELEASE_NAME-gpl-sources.tar.xz"
}

case "${1:-}" in
  loongarch) cmd_loongarch ;;
  linx) cmd_linx ;;
  all) cmd_loongarch; cmd_linx ;;
  verify-clean) shift; cmd_verify_clean "${1:-}" ;;
  package-release) cmd_package_release ;;
  -h|--help|help) usage ;;
  *) usage >&2; exit 2 ;;
esac
