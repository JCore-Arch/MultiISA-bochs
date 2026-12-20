#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
# Prepare external boot assets for the five-ISA login matrix.
#
# Usage:
#   tools/prepare_boot_images.sh convert  <src> <dst>
#       Convert a qcow2/other image to raw with qemu-img.
#   tools/prepare_boot_images.sh provision <arch> <raw-image>
#       Provision the root ext4 partition in-place (no root / losetup needed):
#       machine-id, root+bochs password "bochs", hostname, fstab, firstboot
#       mask, serial-getty autologin.  arch = amd64 | riscv64 | arm64.
#   tools/prepare_boot_images.sh fetch [--build-kernels]
#       Download Debian 13 nocloud images, verify SHA512SUMS, fetch OpenSBI
#       1.9 fw_jump, and install the guest kernel payload from
#       GUEST_KERNELS_URL (or build it locally with --build-kernels).
#   tools/prepare_boot_images.sh all
#       Convert + provision every image expected under boot.fs/, extract the
#       arm64 vmlinuz, and assemble the riscv64 OpenSBI/kernel/initrd pair.
#
# Environment overrides:
#   SRC_DIR   directory holding the downloaded raw/qcow2 images
#             (default: boot.fs/.download)
#   PW_HASH   pre-computed SHA-512 crypt hash for password "bochs"
#   ROOT_PARTUUID  (riscv64) force root partition PARTUUID to this value
#   DEBIAN_CLOUD_BASE  Debian cloud image base URL (trixie/latest)
#   OPENSBI_URL        OpenSBI 1.9 fw_jump tarball URL
#   OPENSBI_SHA256     expected SHA256 of the OpenSBI tarball (default: 1.9)
#   GUEST_KERNELS_URL  guest kernel release tarball URL
#   GUEST_KERNELS_SHA256  optional expected SHA256 of the guest kernel archive
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BOOT="$ROOT/boot.fs"
SRC_DIR="${SRC_DIR:-$BOOT/.download}"
PW_HASH="${PW_HASH:-}"
DEBIAN_CLOUD_BASE="${DEBIAN_CLOUD_BASE:-https://cloud.debian.org/images/cloud/trixie/latest}"
OPENSBI_VERSION="${OPENSBI_VERSION:-1.9}"
OPENSBI_URL="${OPENSBI_URL:-https://github.com/riscv-software-src/opensbi/releases/download/v1.9/opensbi-1.9-rv-bin.tar.xz}"
OPENSBI_SHA256="${OPENSBI_SHA256:-7deb9e0ca589aa365b8588cae310f615dea68ba18b63917dd059b39577a59e9b}"
GUEST_KERNELS_VERSION="${GUEST_KERNELS_VERSION:-0.7.0}"
GUEST_KERNELS_URL="${GUEST_KERNELS_URL:-https://github.com/JCore-Arch/MultiISA-bochs/releases/download/v0.7.0/multiisa-guest-kernels-v0.7.0-bin.tar.xz}"
GUEST_KERNELS_SHA256="${GUEST_KERNELS_SHA256:-7341ae7228691a2c78c6becccba8cabe745c30e2f8fa8e1ba404db9c3c1d44ae}"
RISCV_MODULES=(virtio virtio_ring virtio_mmio virtio-rng virtio_blk crc16 crc32c_generic mbcache jbd2 ext4)

# Linux root partition type GUIDs (GPT)
ROOT_TYPE_AMD64="4f68bce3-e8cd-4db1-96e7-fbcaf984b709"
ROOT_TYPE_RISCV="72ec70a6-cf74-40e6-bd49-4bda08e8f224"
ROOT_TYPE_ARM64="b921b045-1df0-41c3-af44-4c6f280d3fae"

die() { echo "error: $*" >&2; exit 1; }
need() { command -v "$1" >/dev/null 2>&1 || die "missing tool: $1"; }

cmd_convert() {
  local src="${1:-}" dst="${2:-}"
  [[ -n "$src" && -n "$dst" ]] || die "usage: $0 convert <src> <dst>"
  [[ -f "$src" ]] || die "missing source image: $src"
  need qemu-img
  mkdir -p "$(dirname "$dst")"
  local fmt
  fmt="$(qemu-img info --output=json "$src" | python3 -c 'import json,sys; print(json.load(sys.stdin)["format"])')"
  if [[ "$fmt" == "raw" ]]; then
    if [[ "$(realpath "$src")" != "$(realpath -m "$dst")" ]]; then
      cp --reflink=auto --sparse=always "$src" "$dst"
    fi
  else
    echo "converting $src ($fmt) -> $dst (raw)"
    qemu-img convert -O raw "$src" "$dst"
  fi
  echo "raw image ready: $dst ($(stat -c%s "$dst") bytes)"
}

# Print "start_sector size_sectors" of the Linux root partition.
gpt_root_part() {
  local img="$1" type="$2"
  python3 - "$img" "$type" <<'PY'
import struct, sys, uuid
img, want = sys.argv[1], sys.argv[2]
with open(img, "rb") as f:
    f.seek(512)
    hdr = f.read(512)
    if hdr[:8] != b"EFI PART":
        sys.exit("no GPT header in " + img)
    ent_lba = struct.unpack_from("<Q", hdr, 72)[0]
    nent = struct.unpack_from("<I", hdr, 80)[0]
    esz = struct.unpack_from("<I", hdr, 84)[0]
    f.seek(ent_lba * 512)
    data = f.read(nent * esz)
for i in range(nent):
    e = data[i * esz:(i + 1) * esz]
    if e[:16] == b"\0" * 16:
        continue
    tu = str(uuid.UUID(bytes_le=e[0:16]))
    if tu == want:
        first, last = struct.unpack_from("<QQ", e, 32)
        print(first, last - first + 1)
        sys.exit(0)
sys.exit("root partition (%s) not found in %s" % (want, img))
PY
}

# Extract a partition, run a provisioning callback on it, write it back.
provision_partition() {
  local img="$1" start="$2" size="$3" work="$4" arch="$5" pw_hash="$6"
  local part="$work/root.ext4"
  dd if="$img" of="$part" bs=512 skip="$start" count="$size" status=none conv=sparse
  python3 "$work/provision.py" "$part" "$arch" "$pw_hash"
  e2fsck -fy "$part" >/dev/null 2>&1 || true
  dd if="$part" of="$img" bs=512 seek="$start" conv=notrunc status=none
  rm -f "$part"
}

write_provision_py() {
  local work="$1"
  cat > "$work/provision.py" <<'PY'
import atexit, os, shutil, subprocess, sys, tempfile

fs, arch, pw_hash = sys.argv[1], sys.argv[2], sys.argv[3]
work = tempfile.mkdtemp(prefix="bxprov-")
atexit.register(shutil.rmtree, work, ignore_errors=True)

def dbg(cmd):
    return subprocess.run(["debugfs", "-R", cmd, fs], capture_output=True, text=True).stdout

def write_file(path, content, mode="0100644", gid=None):
    tmp = os.path.join(work, os.path.basename(path))
    with open(tmp, "w") as f:
        f.write(content)
    cmds = [f"rm {path}", f"write {tmp} {path}", f"sif {path} mode {mode}"]
    if gid is not None:
        cmds.append(f"sif {path} gid {gid}")
    run_dbg(cmds)

def run_dbg(cmds):
    script = os.path.join(work, "cmds.txt")
    with open(script, "w") as f:
        f.write("\n".join(cmds) + "\n")
    r = subprocess.run(["debugfs", "-w", "-f", script, fs], capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stderr)
        raise SystemExit("debugfs failed for %s" % fs)

# --- hostname / machine-id ---
write_file("/etc/hostname", "bochs\n")
machine_id = os.urandom(16).hex()
write_file("/etc/machine-id", machine_id + "\n", mode="0100444")

# --- shadow / passwd / group ---
shadow = dbg("cat /etc/shadow")
lines = []
for ln in shadow.splitlines():
    if ln.startswith("root:"):
        parts = ln.split(":")
        parts[1] = pw_hash
        if arch == "riscv64":
            # virt machines have no RTC; keep the password change day valid.
            parts[2] = "1"
        ln = ":".join(parts)
    lines.append(ln)
if not any(l.startswith("bochs:") for l in lines):
    day = "1" if arch == "riscv64" else "19000"
    lines.append("bochs:%s:%s:0:99999:7:::" % (pw_hash, day))
write_file("/etc/shadow", "\n".join(lines) + "\n", mode="0100640", gid="42")

passwd = dbg("cat /etc/passwd")
if not any(l.startswith("bochs:") for l in passwd.splitlines()):
    passwd = passwd.rstrip("\n") + "\nbochs:x:1000:1000::/home/bochs:/bin/bash\n"
write_file("/etc/passwd", passwd)

group = dbg("cat /etc/group")
if not any(l.startswith("bochs:") for l in group.splitlines()):
    group = group.rstrip("\n") + "\nbochs:x:1000:\n"
write_file("/etc/group", group)

# --- fstab: comment out /boot/efi, and sync riscv64 root PARTUUID ---
part_uuid = os.environ.get("ROOT_PARTUUID", "0692ea27-98d7-4f7c-8c8b-37eb40444e8b")
fstab = dbg("cat /etc/fstab")
out = []
for ln in fstab.splitlines():
    stripped = ln.lstrip()
    if not stripped.startswith("#") and " /boot/efi " in (" " + ln + " "):
        ln = "# " + ln
    elif arch == "riscv64" and not stripped.startswith("#"):
        cols = ln.split()
        if len(cols) >= 4 and cols[1] == "/":
            if part_uuid:
                cols[0] = f"PARTUUID={part_uuid}"
            opts = [o for o in cols[3].split(",") if o != "x-systemd.growfs"]
            cols[3] = ",".join(opts) or "defaults"
            ln = "\t".join(cols)
    out.append(ln)
write_file("/etc/fstab", "\n".join(out) + "\n")

# --- systemd: mask firstboot, serial-getty autologin ---
run_dbg(["symlink /etc/systemd/system/systemd-firstboot.service /dev/null"])
run_dbg(["mkdir /etc/systemd/system/serial-getty@ttyS0.service.d"])
write_file("/etc/systemd/system/serial-getty@ttyS0.service.d/autologin.conf",
           "[Service]\nExecStart=\nExecStart=-/sbin/agetty --autologin root --noclear %I $TERM\n")

if arch == "riscv64":
    # Avoid journald/networkd/timesyncd/apparmor spinning in the interpreter.
    for unit in (
        "apparmor.service",
        "systemd-networkd.service",
        "systemd-networkd.socket",
        "systemd-timesyncd.service",
        "unattended-upgrades.service",
        "grub-common.service",
        "e2scrub_reap.service",
        "systemd-journal-flush.service",
        "systemd-journal-catalog-update.service",
    ):
        run_dbg([f"symlink /etc/systemd/system/{unit} /dev/null"])
    write_file("/etc/systemd/journald.conf",
               "[Journal]\nStorage=none\nForwardToKMsg=no\nForwardToConsole=no\n")
    pam_sess = dbg("cat /etc/pam.d/common-session")
    if pam_sess:
        pam_out = [
            ("# " + l if not l.lstrip().startswith("#") and "pam_systemd.so" in l else l)
            for l in pam_sess.splitlines()
        ]
        write_file("/etc/pam.d/common-session", "\n".join(pam_out) + "\n")
print("provisioned %s (%s)" % (fs, arch))
PY
}

# Patch GPT partition unique GUID (and recompute headers) so PARTUUID matches.
patch_root_partuuid() {
  local img="$1" type="$2" new_uuid="$3"
  python3 - "$img" "$type" "$new_uuid" <<'PY'
import struct, sys, uuid, zlib
img, want, new_uuid = sys.argv[1], sys.argv[2], sys.argv[3]
with open(img, "r+b") as f:
    f.seek(512)
    hdr = bytearray(f.read(512))
    if hdr[:8] != b"EFI PART":
        sys.exit("no GPT header")
    hdr_size = struct.unpack_from("<I", hdr, 12)[0]
    ent_lba = struct.unpack_from("<Q", hdr, 72)[0]
    nent = struct.unpack_from("<I", hdr, 80)[0]
    esz = struct.unpack_from("<I", hdr, 84)[0]
    f.seek(ent_lba * 512)
    ents = bytearray(f.read(nent * esz))
    found = False
    for i in range(nent):
        off = i * esz
        e = ents[off:off + esz]
        if e[:16] == b"\0" * 16:
            continue
        if str(uuid.UUID(bytes_le=bytes(e[0:16]))) == want:
            ents[off + 16:off + 32] = uuid.UUID(new_uuid).bytes_le
            found = True
            break
    if not found:
        sys.exit("root partition not found")
    f.seek(ent_lba * 512)
    f.write(ents)
    # primary header: entries CRC at 88, header CRC at 16 (zeroed for calc)
    struct.pack_into("<I", hdr, 88, zlib.crc32(ents) & 0xFFFFFFFF)
    struct.pack_into("<I", hdr, 16, 0)
    hdr_crc = zlib.crc32(bytes(hdr[:hdr_size])) & 0xFFFFFFFF
    struct.pack_into("<I", hdr, 16, hdr_crc)
    f.seek(512)
    f.write(hdr)
    # backup GPT at last LBA
    f.seek(0, 2)
    fsize = f.tell()
    last_lba = fsize // 512 - 1
    f.seek(last_lba * 512)
    bhdr = bytearray(f.read(512))
    bhdr[:hdr_size] = hdr[:hdr_size]
    # backup header stores its own LBA in field 24
    struct.pack_into("<Q", bhdr, 24, last_lba)
    struct.pack_into("<I", bhdr, 16, 0)
    bcrc = zlib.crc32(bytes(bhdr[:hdr_size])) & 0xFFFFFFFF
    struct.pack_into("<I", bhdr, 16, bcrc)
    f.seek(last_lba * 512)
    f.write(bhdr)
print("patched root PARTUUID -> %s" % new_uuid)
PY
}

cmd_provision() {
  local arch="${1:-}" img="${2:-}"
  [[ -n "$arch" && -n "$img" ]] || die "usage: $0 provision <amd64|riscv64|arm64> <raw-image>"
  local type
  case "$arch" in
    amd64)   type="$ROOT_TYPE_AMD64" ;;
    riscv64) type="$ROOT_TYPE_RISCV" ;;
    arm64)   type="$ROOT_TYPE_ARM64" ;;
    *) die "unknown arch: $arch" ;;
  esac
  [[ -f "$img" ]] || die "missing image: $img"
  need debugfs; need e2fsck; need python3; need openssl
  local pw_hash="${PW_HASH:-$(openssl passwd -6 -salt bochstest bochs)}"
  local start size
  read -r start size < <(gpt_root_part "$img" "$type")
  local work
  work="$(mktemp -d)"
  write_provision_py "$work"
  provision_partition "$img" "$start" "$size" "$work" "$arch" "$pw_hash"
  if [[ "$arch" == "riscv64" ]]; then
    local part_uuid="${ROOT_PARTUUID:-0692ea27-98d7-4f7c-8c8b-37eb40444e8b}"
    if [[ -n "$part_uuid" ]]; then
      patch_root_partuuid "$img" "$type" "$part_uuid"
    fi
  fi
  rm -rf "$work"
  echo "provisioned: $img"
}

download() {
  local url="$1" dst="$2"
  [[ -s "$dst" ]] && return 0
  mkdir -p "$(dirname "$dst")"
  echo "downloading $url"
  curl -fL --retry 3 --retry-delay 2 -o "$dst.part" "$url"
  mv "$dst.part" "$dst"
}

verify_sha512() {
  local file="$1" sums="$2"
  local base
  base="$(basename "$file")"
  [[ -f "$sums" ]] || die "missing SHA512SUMS: $sums"
  local line
  line="$(grep -E "[[:space:]]\\*?${base}\$" "$sums" | tail -n1 || true)"
  [[ -n "$line" ]] || die "no SHA512 entry for $base"
  local dir
  dir="$(dirname "$file")"
  (cd "$dir" && printf '%s\n' "$line" | sha512sum -c -) || die "SHA512 mismatch: $file"
}

verify_sha256_value() {
  local file="$1" want="$2" label="${3:-$1}"
  local got
  got="$(sha256sum "$file" | awk '{print $1}')"
  [[ "$got" == "$want" ]] || die "SHA256 mismatch for $label: expected $want, got $got"
}

decompress_kernel() {
  local src="$1" dst="$2"
  python3 - "$src" "$dst" <<'PY'
import gzip, lzma, subprocess, sys

src, dst = sys.argv[1], sys.argv[2]
data = open(src, "rb").read()

def decomp(blob):
    if blob[:2] == b"\x1f\x8b":
        return gzip.decompress(blob)
    if blob[:6] == b"\xfd7zXZ\x00":
        return lzma.decompress(blob)
    if blob[:4] == b"\x28\xb5\x2f\xfd":
        r = subprocess.run(["zstd", "-dc"], input=blob, capture_output=True)
        return r.stdout if r.returncode == 0 else None
    if blob[:4] == b"\x04\x22\x4d\x18":
        r = subprocess.run(["lz4", "-dc"], input=blob, capture_output=True)
        return r.stdout if r.returncode == 0 else None
    return None

out = None
if data[0x38:0x3c] in (b"ARMd", b"RSC\x05"):
    out = data
elif data[:2] == b"MZ":
    limit = min(len(data) - 8, 262144)
    for off in range(limit):
        sig = data[off:off + 6]
        if sig[:2] in (b"\x1f\x8b",) or sig[:4] in (b"\x28\xb5\x2f\xfd", b"\x04\x22\x4d\x18") or sig[:6] == b"\xfd7zXZ\x00":
            try:
                out = decomp(data[off:])
            except Exception:
                out = None
            if out:
                break
    if out is None:
        out = data
else:
    out = decomp(data)
    if out is None:
        out = data
with open(dst, "wb") as f:
    f.write(out)
print("kernel image %s: %d -> %d bytes" % (dst, len(data), len(out)))
PY
}

extract_vmlinuz_from_image() {
  local raw="$1" type="$2" out="$3"
  mkdir -p "$SRC_DIR/.work" "$(dirname "$out")"
  local work
  work="$(mktemp -d "$SRC_DIR/.work/extract.XXXXXX")"
  local start size
  read -r start size < <(gpt_root_part "$raw" "$type")
  dd if="$raw" of="$work/root.ext4" bs=512 skip="$start" count="$size" status=none conv=sparse
  local listing kname
  listing="$(debugfs -R "ls -p /boot" "$work/root.ext4" 2>/dev/null || true)"
  kname="$(printf '%s\n' "$listing" | python3 -c '
import sys
vmlinuz, vmlinux = [], []
for line in sys.stdin:
    parts = line.strip().split("/")
    if len(parts) <= 5:
        continue
    name = parts[5]
    if name.endswith((".old", ".bak")) or "-dbg" in name:
        continue
    if name.startswith("vmlinuz"):
        vmlinuz.append(name)
    elif name.startswith("vmlinux"):
        vmlinux.append(name)
chosen = sorted(vmlinuz)[-1] if vmlinuz else (sorted(vmlinux)[-1] if vmlinux else "")
print(chosen)')"
  if [[ -z "$kname" ]]; then
    echo "debugfs /boot listing:" >&2
    printf '%s\n' "$listing" >&2
    rm -rf "$work"
    die "vmlinuz/vmlinux not found in /boot of $raw"
  fi
  debugfs -R "dump /boot/$kname $work/vmlinuz" "$work/root.ext4" >/dev/null 2>&1
  decompress_kernel "$work/vmlinuz" "$out"
  rm -rf "$work"
}

combine_riscv_opensbi() {
  local fw="$SRC_DIR/opensbi-1.9-fw_jump.bin"
  [[ -f "$fw" ]] || fw="$BOOT/riscv-boot/opensbi-1.9-fw_jump.bin"
  local kernel="$BOOT/riscv-boot/linux-image"
  local out="$BOOT/riscv-boot/opensbi19-clean-linux.bin"
  [[ -f "$fw" && -f "$kernel" ]] || return 0
  python3 - "$fw" "$kernel" "$out" <<'PY'
import sys
fw = open(sys.argv[1], "rb").read()
kernel = open(sys.argv[2], "rb").read()
offset = 0x200000
if len(fw) > offset:
    raise SystemExit("fw_jump.bin larger than 2 MiB offset")
with open(sys.argv[3], "wb") as f:
    f.write(fw.ljust(offset, b"\0"))
    f.write(kernel)
print("assembled %s (fw=%d, kernel=%d at +%#x)" % (sys.argv[3], len(fw), len(kernel), offset))
PY
}

build_riscv_initrd() {
  local raw="$1" out="$BOOT/riscv-boot/initrd-vio.img"
  local cc="${RISCV_CROSS_COMPILE:-riscv64-linux-gnu-}gcc"
  command -v "$cc" >/dev/null 2>&1 || die "missing compiler: $cc"
  need debugfs
  local build="${GUEST_KERNELS_OUT:-$ROOT/build-linux/guest-kernels}/riscv64"
  mkdir -p "$build" "$SRC_DIR/.work" "$(dirname "$out")"
  "$cc" -static -O2 -ffreestanding -fno-builtin -fno-stack-protector \
    -fno-pie -no-pie -nostdlib -Wl,-e,_start \
    -o "$build/init" "$ROOT/tools/riscv-login/init.c"
  local work
  work="$(mktemp -d "$SRC_DIR/.work/riscv-initrd.XXXXXX")"
  mkdir -p "$work/root/lib/modules" "$work/mods"
  local start size
  read -r start size < <(gpt_root_part "$raw" "$ROOT_TYPE_RISCV")
  dd if="$raw" of="$work/root.ext4" bs=512 skip="$start" count="$size" status=none conv=sparse
  debugfs -R "rdump /lib/modules $work/mods" "$work/root.ext4" >/dev/null 2>&1 || true
  local m found
  for m in "${RISCV_MODULES[@]}"; do
    local pat="${m//[-_]/[-_]}"
    found="$(find "$work/mods" -type f \( -name "$pat.ko" -o -name "$pat.ko.xz" -o -name "$pat.ko.zst" \) | head -n1)"
    if [[ -n "$found" ]]; then
      case "$found" in
        *.xz)  xz -dc "$found" > "$work/root/lib/modules/$m.ko" ;;
        *.zst) zstd -dc "$found" > "$work/root/lib/modules/$m.ko" ;;
        *)     cp "$found" "$work/root/lib/modules/$m.ko" ;;
      esac
    else
      echo "warning: riscv64 module $m not found in $raw" >&2
    fi
  done
  python3 "$ROOT/tools/guest-kernels/linx/mkcpio.py" --root "$work/root" \
    --init "$build/init" --output "$out"
  rm -rf "$work"
}

install_guest_kernels() {
  local archive="$1"
  [[ -f "$archive" ]] || die "missing guest kernel archive: $archive"
  local tmp
  tmp="$(mktemp -d)"
  tar -xJf "$archive" -C "$tmp"
  local sums
  sums="$(find "$tmp" -type f -name 'SHA256SUMS' | head -n1)"
  [[ -n "$sums" ]] || { rm -rf "$tmp"; die "SHA256SUMS not found in $archive"; }
  (cd "$(dirname "$sums")" && sha256sum -c SHA256SUMS >/dev/null) \
    || { rm -rf "$tmp"; die "SHA256SUMS verification failed for $archive"; }
  local la lx
  la="$(find "$tmp" -type f -path '*/loongarch/vmlinux' | head -n1)"
  lx="$(find "$tmp" -type f \( -path '*/linx/vmlinux' -o -name 'linx-vmlinux.elf' \) | head -n1)"
  [[ -n "$la" ]] || { rm -rf "$tmp"; die "loongarch/vmlinux not found in $archive"; }
  [[ -n "$lx" ]] || { rm -rf "$tmp"; die "linx/vmlinux not found in $archive"; }
  mkdir -p "$BOOT/loongarch-boot" "$BOOT/linx-boot"
  cp "$la" "$BOOT/loongarch-boot/vmlinux"
  cp "$lx" "$BOOT/linx-boot/linx-vmlinux.elf"
  local c
  while IFS= read -r -d '' c; do
    cp "$c" "$BOOT/linx-boot/"
  done < <(find "$tmp" -type f -name 'linx-initramfs-login.cpio' -print0)
  rm -rf "$tmp"
  echo "installed guest kernels from $archive"
}

cmd_fetch() {
  local build_kernels=0
  while [[ $# -gt 0 ]]; do
    case "$1" in
      --build-kernels) build_kernels=1 ;;
      *) die "unknown fetch option: $1" ;;
    esac
    shift
  done
  need curl; need sha512sum; need sha256sum; need python3; need tar
  mkdir -p "$SRC_DIR" "$BOOT/riscv-boot" "$BOOT/loongarch-boot" "$BOOT/linx-boot"

  download "$DEBIAN_CLOUD_BASE/SHA512SUMS" "$SRC_DIR/SHA512SUMS"
  local arch f
  for arch in amd64 arm64 riscv64; do
    f="$SRC_DIR/debian-13-nocloud-$arch.qcow2"
    download "$DEBIAN_CLOUD_BASE/debian-13-nocloud-$arch.qcow2" "$f"
    verify_sha512 "$f" "$SRC_DIR/SHA512SUMS"
  done

  local fw="$SRC_DIR/opensbi-1.9-fw_jump.bin"
  if [[ ! -s "$fw" ]]; then
    local tarball="$SRC_DIR/opensbi-${OPENSBI_VERSION}-rv-bin.tar.xz"
    download "$OPENSBI_URL" "$tarball"
    if [[ -n "$OPENSBI_SHA256" ]]; then
      verify_sha256_value "$tarball" "$OPENSBI_SHA256" "opensbi-${OPENSBI_VERSION}-rv-bin.tar.xz"
    fi
    local tmp
    tmp="$(mktemp -d)"
    tar -xJf "$tarball" -C "$tmp"
    local found
    found="$(find "$tmp" -type f -path '*/lp64/generic/firmware/fw_jump.bin' | head -n1)"
    [[ -n "$found" ]] || { rm -rf "$tmp"; die "lp64/generic/firmware/fw_jump.bin not found in $tarball"; }
    cp "$found" "$fw"
    rm -rf "$tmp"
  fi
  cp "$fw" "$BOOT/riscv-boot/opensbi-${OPENSBI_VERSION}-fw_jump.bin"

  local pkg="$SRC_DIR/multiisa-guest-kernels-v${GUEST_KERNELS_VERSION}-bin.tar.xz"
  if [[ "$build_kernels" == 1 ]]; then
    "$ROOT/tools/build_guest_kernels.sh" all
    "$ROOT/tools/build_guest_kernels.sh" package-release
    pkg="$ROOT/dist/multiisa-guest-kernels-v${GUEST_KERNELS_VERSION}-bin.tar.xz"
  else
    download "$GUEST_KERNELS_URL" "$pkg"
    if [[ -n "$GUEST_KERNELS_SHA256" ]]; then
      verify_sha256_value "$pkg" "$GUEST_KERNELS_SHA256" "$(basename "$pkg")"
    fi
  fi
  install_guest_kernels "$pkg"
  echo "prepare_boot_images fetch: done"
}

cmd_all() {
  mkdir -p "$SRC_DIR" "$BOOT/amd64-boot" "$BOOT/riscv-boot" "$BOOT/arm64-boot" "$BOOT/linx-boot" "$BOOT/loongarch-boot"
  local rc=0
  # x86-64 Debian 13 nocloud
  if [[ -f "$SRC_DIR/debian-13-nocloud-amd64.qcow2" || -f "$SRC_DIR/debian-13-nocloud-amd64.raw" ]]; then
    local src="$SRC_DIR/debian-13-nocloud-amd64.qcow2"
    [[ -f "$src" ]] || src="$SRC_DIR/debian-13-nocloud-amd64.raw"
    (
      cmd_convert "$src" "$BOOT/amd64-boot/debian-13-nocloud-amd64-test.raw"
      cmd_provision amd64 "$BOOT/amd64-boot/debian-13-nocloud-amd64-test.raw"
    ) || rc=1
  fi
  # RISC-V64 Debian 13 nocloud
  if [[ -f "$SRC_DIR/debian-13-nocloud-riscv64.qcow2" || -f "$SRC_DIR/debian-13-nocloud-riscv64.raw" ]]; then
    local src="$SRC_DIR/debian-13-nocloud-riscv64.qcow2"
    [[ -f "$src" ]] || src="$SRC_DIR/debian-13-nocloud-riscv64.raw"
    (
      cmd_convert "$src" "$BOOT/riscv-boot/debian-13-nocloud-riscv64-test.raw"
      ROOT_PARTUUID="${ROOT_PARTUUID:-0692ea27-98d7-4f7c-8c8b-37eb40444e8b}" \
        cmd_provision riscv64 "$BOOT/riscv-boot/debian-13-nocloud-riscv64-test.raw"
      if command -v debugfs >/dev/null 2>&1; then
        extract_vmlinuz_from_image "$BOOT/riscv-boot/debian-13-nocloud-riscv64-test.raw" \
          "$ROOT_TYPE_RISCV" "$BOOT/riscv-boot/linux-image"
        combine_riscv_opensbi
        build_riscv_initrd "$BOOT/riscv-boot/debian-13-nocloud-riscv64-test.raw"
      fi
    ) || rc=1
  fi
  # ARM64: extract Debian kernel vmlinuz (arm64 Image) -> boot.fs/arm64-boot/vmlinuz
  if [[ -f "$SRC_DIR/debian-13-nocloud-arm64.qcow2" || -f "$SRC_DIR/debian-13-nocloud-arm64.raw" ]]; then
    local asrc="$SRC_DIR/debian-13-nocloud-arm64.qcow2"
    [[ -f "$asrc" ]] || asrc="$SRC_DIR/debian-13-nocloud-arm64.raw"
    (
      mkdir -p "$SRC_DIR/.work"
      local araw
      araw="$(mktemp "$SRC_DIR/.work/arm64.XXXXXX.raw")"
      trap 'rm -f "$araw"' EXIT
      cmd_convert "$asrc" "$araw"
      extract_vmlinuz_from_image "$araw" "$ROOT_TYPE_ARM64" "$BOOT/arm64-boot/vmlinuz"
    ) || rc=1
  fi
  if [[ "$rc" -ne 0 ]]; then
    die "prepare_boot_images: one or more architectures failed"
  fi
  echo "prepare_boot_images: done"
}

main() {
  local sub="${1:-}"
  case "$sub" in
    -h|--help|help)
      sed -n '4,30p' "$0"
      exit 0
      ;;
  esac
  shift || true
  case "$sub" in
    convert)   cmd_convert "$@" ;;
    provision) cmd_provision "$@" ;;
    fetch)     cmd_fetch "$@" ;;
    all)       cmd_all ;;
    *) die "usage: $0 {convert <src> <dst>|provision <arch> <raw>|fetch [--build-kernels]|all}" ;;
  esac
}

main "$@"
