# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""Five-ISA headless Linux login matrix.

These tests need the large external images under boot.fs/ and are skipped
unless ``--run-linux-boot`` is passed.  Console logs are written to logs/;
stdout/stderr and result artifacts are written under tests/pytest/login/.
"""

from __future__ import annotations

import os
import re
import shutil
import socket
import subprocess
import time
from pathlib import Path

import pytest

from conftest import (
    BOCHS,
    CFG_DIR,
    LOGIN_DIR,
    LOGS_DIR,
    ROOT,
    read_text,
)

pytestmark = pytest.mark.linux_boot

X86_IMAGE = ROOT / "boot.fs" / "amd64-boot" / "debian-13-nocloud-amd64-test.raw"
RISCV_IMAGE = ROOT / "boot.fs" / "riscv-boot" / "debian-13-nocloud-riscv64-test.raw"
RISCV_KERNEL = ROOT / "boot.fs" / "riscv-boot" / "opensbi19-clean-linux.bin"
RISCV_INITRD = ROOT / "boot.fs" / "riscv-boot" / "initrd-vio.img"
ARM64_KERNEL = ROOT / "boot.fs" / "arm64-boot" / "vmlinuz"
LOONG_KERNEL = ROOT / "boot.fs" / "loongarch-boot" / "vmlinux"
LINX_KERNEL = ROOT / "boot.fs" / "linx-boot" / "linx-vmlinux.elf"
LINX_INITRD = ROOT / "boot.fs" / "linx-boot" / "linx-initramfs-login.cpio"
ARM64_CPIO = ROOT / "tests" / "arm64-login-build" / "arm64-login.cpio"


def require(path: Path, label: str) -> None:
    if not path.exists():
        pytest.skip(f"missing {label}: {path}")


def clear_stale_image_locks(cfg_path: Path) -> None:
    """Drop .lock files left by a previous emulator that is no longer running."""
    text = cfg_path.read_text(encoding="utf-8", errors="replace")
    for match in re.finditer(r'path="([^"]+\.raw)"', text):
        image = ROOT / match.group(1)
        lock = Path(str(image) + ".lock")
        if not lock.exists():
            continue
        if shutil.which("fuser"):
            # fuser returns 0 when a process still has the image open.
            in_use = subprocess.run(
                ["fuser", str(image)], capture_output=True, text=True
            )
        else:
            in_use = subprocess.run(
                ["pgrep", "-x", "bochs"], capture_output=True, text=True
            )
        if in_use.returncode != 0:
            lock.unlink(missing_ok=True)


def read_shared(path: Path) -> str:
    return read_text(path)


def start_bochs(name: str, cfg: str, env: dict[str, str] | None = None):
    out_path = LOGIN_DIR / f"{name}.out"
    err_path = LOGIN_DIR / f"{name}.err"
    out_path.unlink(missing_ok=True)
    err_path.unlink(missing_ok=True)
    out_f = out_path.open("w", encoding="utf-8", errors="replace")
    err_f = err_path.open("w", encoding="utf-8", errors="replace")
    proc = subprocess.Popen(
        [str(BOCHS), "-q", "-f", str(CFG_DIR / cfg)],
        cwd=str(ROOT),
        env=env,
        stdin=subprocess.DEVNULL,
        stdout=out_f,
        stderr=err_f,
        text=True,
    )
    return proc, out_f, err_f, out_path, err_path


def stop_bochs(proc, out_f, err_f) -> None:
    if proc.poll() is None:
        proc.kill()
        proc.wait(timeout=10)
    out_f.close()
    err_f.close()


STALL_TIMEOUT = 180.0
PROGRESS_INTERVAL = 30.0
ANSI_RE = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]|\x1b[A-Za-z]")


def _last_console_line(text: str) -> str:
    cleaned = ANSI_RE.sub("", text).replace("\r", "\n")
    for line in reversed(cleaned.splitlines()):
        stripped = line.strip()
        if stripped:
            return stripped[:120]
    return "(waiting for first serial output)"


def run_console_login(
    name: str,
    cfg: str,
    machine: str,
    markers: list[str],
    timeout: float,
    env: dict[str, str] | None = None,
    stall_timeout: float = STALL_TIMEOUT,
) -> tuple[str, str]:
    console_path = LOGS_DIR / f"bochs-console-{machine}.log"
    console_path.unlink(missing_ok=True)
    proc, out_f, err_f, out_path, err_path = start_bochs(name, cfg, env)
    start_ts = time.time()
    deadline = start_ts + timeout
    last_len = 0
    last_growth_ts = start_ts
    next_report_ts = start_ts + PROGRESS_INTERVAL
    console = ""
    try:
        while time.time() < deadline:
            now = time.time()
            console = read_shared(console_path)
            if len(console) != last_len:
                last_len = len(console)
                last_growth_ts = now
            if all(marker in console for marker in markers):
                break
            if "Kernel panic - not syncing:" in console:
                break
            if proc.poll() is not None:
                break
            if now - last_growth_ts >= stall_timeout:
                print(
                    f"\n[{name} +{int(now - start_ts)}s] "
                    f"console stalled for {int(stall_timeout)}s "
                    f"({last_len} bytes); aborting early",
                    flush=True,
                )
                break
            if now >= next_report_ts:
                print(
                    f"\n[{name} +{int(now - start_ts)}s] "
                    f"{last_len} bytes | {_last_console_line(console)}",
                    flush=True,
                )
                next_report_ts = now + PROGRESS_INTERVAL
            time.sleep(1.0)
    finally:
        stop_bochs(proc, out_f, err_f)
    console = read_shared(console_path)
    combined = console + "\n" + read_shared(out_path) + "\n" + read_shared(err_path)
    return console, combined


def test_x86_64_serial_login() -> None:
    require(X86_IMAGE, "x86-64 Debian test image")
    cfg_path = CFG_DIR / "bochsrc.amd64-serial"
    clear_stale_image_locks(cfg_path)
    match = re.search(
        r"mode=socket-server,\s*dev=[^:\r\n]+:(\d+)", cfg_path.read_text()
    )
    assert match, f"cannot find serial socket port in {cfg_path}"
    port = int(match.group(1))

    console_path = LOGS_DIR / "bochs-console-x86-serial.log"
    console_path.unlink(missing_ok=True)
    proc, out_f, err_f, out_path, err_path = start_bochs("x86_64-serial", cfg_path.name)
    sock = None
    buf = bytearray()
    deadline = time.time() + 900
    try:
        while time.time() < deadline:
            try:
                sock = socket.create_connection(("127.0.0.1", port), timeout=2)
                break
            except OSError:
                if proc.poll() is not None:
                    break
                time.sleep(1.0)
        if sock is None:
            pytest.fail(
                "could not connect to x86 serial socket; "
                f"see {out_path} and {err_path}"
            )
        sock.settimeout(1.0)
        buf = bytearray()
        shell = False
        login_sent = False
        start_ts = time.time()
        last_len = 0
        last_growth_ts = start_ts
        next_report_ts = start_ts + PROGRESS_INTERVAL
        while time.time() < deadline:
            try:
                chunk = sock.recv(8192)
                if chunk:
                    buf.extend(chunk)
            except socket.timeout:
                pass
            now = time.time()
            if len(buf) != last_len:
                last_len = len(buf)
                last_growth_ts = now
            text = buf.decode("utf-8", "replace")
            if "root@bochs" in text:
                shell = True
                break
            if "Kernel panic - not syncing:" in text:
                break
            if not login_sent and re.search(r"login:\s*$", text, re.MULTILINE):
                sock.sendall(b"root\r")
                login_sent = True
            if login_sent and "Password:" in text:
                sock.sendall(b"bochs\r")
                login_sent = False
            if proc.poll() is not None:
                break
            if now - last_growth_ts >= STALL_TIMEOUT:
                print(
                    f"\n[x86_64-serial +{int(now - start_ts)}s] "
                    f"serial stalled for {int(STALL_TIMEOUT)}s "
                    f"({last_len} bytes); aborting early",
                    flush=True,
                )
                break
            if now >= next_report_ts:
                print(
                    f"\n[x86_64-serial +{int(now - start_ts)}s] "
                    f"{last_len} bytes | {_last_console_line(text)}",
                    flush=True,
                )
                next_report_ts = now + PROGRESS_INTERVAL
        if not shell:
            pytest.fail(
                "x86 serial login did not reach root@bochs; "
                f"transcript tail:\n{text[-4000:]}\n"
                f"artifacts: {out_path} {err_path} {console_path}"
            )
        for command, marker in [
            ("echo SERIAL_LOGIN_$((6*7))", "SERIAL_LOGIN_42"),
            ("id", "uid=0(root)"),
            ("echo ARCH_$(uname -m)", "ARCH_x86_64"),
        ]:
            sock.sendall((command + "\r").encode())
            until = time.time() + 60
            while time.time() < until:
                try:
                    chunk = sock.recv(8192)
                    if chunk:
                        buf.extend(chunk)
                except socket.timeout:
                    pass
                if marker in buf.decode("utf-8", "replace"):
                    break
            transcript = buf.decode("utf-8", "replace")
            assert marker in transcript, (
                f"x86 serial marker {marker!r} not seen; "
                f"transcript tail:\n{transcript[-4000:]}"
            )
    finally:
        if sock is not None:
            sock.close()
        stop_bochs(proc, out_f, err_f)
        transcript_path = LOGIN_DIR / "x86_64-serial-console.log"
        transcript_path.write_text(
            buf.decode("utf-8", "replace"), encoding="utf-8", errors="replace"
        )
        clear_stale_image_locks(cfg_path)


def test_riscv64_login() -> None:
    require(RISCV_IMAGE, "RISC-V Debian test image")
    require(RISCV_KERNEL, "RISC-V OpenSBI+Linux image")
    require(RISCV_INITRD, "RISC-V login initrd")
    env = os.environ.copy()
    # The test image auto-logs in root on ttyS0.  The first line is consumed
    # as the login user name; the shell prompt then feeds the remaining
    # commands one line at a time.
    env["BOCHS_UART_CMD"] = "true\nid\necho RISCV_LOGIN_OK\necho DONE\n"
    console, combined = run_console_login(
        "riscv64-login",
        "bochsrc.riscv13login.nogui",
        "virt_riscv",
        ["RISCV_LOGIN_OK", "DONE"],
        # Software interpreter + Debian systemd can exceed 15 minutes on a
        # loaded host; allow 25 minutes before declaring a login failure.
        1500,
        env,
    )
    assert "uid=0" in combined, f"RISC-V login failed; console tail:\n{console[-4000:]}"


def test_arm64_login() -> None:
    require(ARM64_KERNEL, "ARM64 kernel")
    if not ARM64_CPIO.exists():
        build_log = LOGIN_DIR / "arm64-initramfs-build.log"
        with build_log.open("w", encoding="utf-8") as log:
            subprocess.run(
                ["bash", "tools/build_arm64_login_initramfs.sh"],
                cwd=str(ROOT),
                stdout=log,
                stderr=subprocess.STDOUT,
                check=True,
            )
    require(ARM64_CPIO, "ARM64 login initramfs")
    console, combined = run_console_login(
        "arm64-login",
        "bochsrc.arm64-login-initrd.nogui",
        "virt_arm",
        ["ARM64-LOGIN-OK", "uid=0(root)"],
        900,
    )
    assert "root@bochs-arm64" in combined, (
        f"ARM64 login failed; console tail:\n{console[-4000:]}"
    )


def test_loongarch64_login() -> None:
    require(LOONG_KERNEL, "LoongArch kernel")
    env = os.environ.copy()
    env["BOCHS_UART_CMD"] = (
        "root\nbochs\necho LOONGARCH_LOGIN_OK\nid\necho DONE\n"
    )
    console, combined = run_console_login(
        "loongarch64-login",
        "bochsrc.la64-linux",
        "virt_loong_linux",
        ["LOONGARCH_LOGIN_OK", "DONE"],
        300,
        env,
    )
    assert "uid=0" in combined, (
        f"LoongArch login failed; console tail:\n{console[-4000:]}"
    )


def test_linxisa_login() -> None:
    require(LINX_KERNEL, "LinxISA kernel")
    require(LINX_INITRD, "LinxISA login initramfs")
    env = os.environ.copy()
    env["LINX_BOCHS_UART_CMD"] = (
        "root\nlinx\nid\necho LINX_LOGIN_OK\necho DONE\n"
    )
    console, combined = run_console_login(
        "linxisa-login",
        "bochsrc.linx-linux-login.nogui",
        "virt_linx",
        ["LINX_LOGIN_OK", "DONE"],
        240,
        env,
    )
    assert "uid=0" in combined, (
        f"LinxISA login failed; console tail:\n{console[-4000:]}"
    )
