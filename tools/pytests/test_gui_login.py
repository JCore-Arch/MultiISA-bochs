# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""Five-ISA X11 GUI login matrix.

Each test opens a real Bochs GUI window, injects synthetic X11 key events,
captures the window, and decodes the VGA text console with the built-in VGA
font.  The image/log artifacts live under tests/pytest/gui and logs/.

Run with:

    pytest -q tools/pytests --run-gui-login

Requires a working X server (native X11 or Xvfb).
"""

from __future__ import annotations

import os
import subprocess
from pathlib import Path

import pytest

from conftest import ROOT
from gui_harness import GUI_DIR, run_gui_login, write_result
from vga_ocr import find_text

pytestmark = pytest.mark.gui

X86_IMAGE = ROOT / "boot.fs" / "amd64-boot" / "debian-13-nocloud-amd64-test.raw"
RISCV_IMAGE = ROOT / "boot.fs" / "riscv-boot" / "debian-13-nocloud-riscv64-test.raw"
RISCV_KERNEL = ROOT / "boot.fs" / "riscv-boot" / "opensbi19-clean-linux.bin"
RISCV_INITRD = ROOT / "boot.fs" / "riscv-boot" / "initrd-vio.img"
ARM64_KERNEL = ROOT / "boot.fs" / "arm64-boot" / "vmlinuz"
ARM64_CPIO = ROOT / "tests" / "arm64-login-build" / "arm64-login.cpio"
LOONG_KERNEL = ROOT / "boot.fs" / "loongarch-boot" / "vmlinux"
LINX_KERNEL = ROOT / "boot.fs" / "linx-boot" / "linx-vmlinux.elf"
LINX_INITRD = ROOT / "boot.fs" / "linx-boot" / "linx-initramfs-login.cpio"


def require(path: Path, label: str) -> None:
    if not path.exists():
        pytest.skip(f"missing {label}: {path}")


def require_gui() -> None:
    pytest.importorskip("PIL")
    pytest.importorskip("Xlib")
    if not os.environ.get("DISPLAY"):
        pytest.skip("DISPLAY is not set; use Xvfb or a native X server")


def test_gui_x86_64_login() -> None:
    require_gui()
    require(X86_IMAGE, "x86-64 Debian test image")
    result = run_gui_login(
        "x86_64-gui",
        "bochsrc.amd64gui",
        console_machine=None,
        wait_markers=["login:"],
        commands=["id", "echo x86-gui-ok"],
        timeout=900,
        login_user="root",
        login_password="bochs",
        shell_markers=["root@bochs"],
        gui_markers=["x86-gui-ok"],
    )
    assert "x86-gui-ok" in result["gui_text"], result["gui_text"][-2000:]
    assert "root@bochs" in result["gui_text"], result["gui_text"][-2000:]
    write_result("x86_64-gui", result, ["x86-gui-ok", "root@bochs"])


def test_gui_riscv64_login() -> None:
    require_gui()
    require(RISCV_IMAGE, "RISC-V Debian test image")
    require(RISCV_KERNEL, "RISC-V OpenSBI+Linux image")
    require(RISCV_INITRD, "RISC-V login initrd")
    result = run_gui_login(
        "riscv64-gui",
        "bochsrc.riscv13login",
        console_machine="virt_riscv",
        wait_markers=["root@bochs"],
        commands=["id", "echo riscv-gui-ok"],
        timeout=900,
        shell_markers=["root@bochs"],
        gui_markers=["riscv-gui-ok"],
    )
    assert "riscv-gui-ok" in result["gui_text"], result["gui_text"][-2000:]
    assert "uid=0" in result["uart_text"], result["uart_text"][-2000:]
    write_result("riscv64-gui", result, ["riscv-gui-ok", "uid=0"])


def test_gui_arm64_login() -> None:
    require_gui()
    require(ARM64_KERNEL, "ARM64 kernel")
    if not ARM64_CPIO.exists():
        build_log = GUI_DIR / "arm64-initramfs-build.log"
        with build_log.open("w", encoding="utf-8") as log:
            subprocess.run(
                ["bash", "tools/build_arm64_login_initramfs.sh"],
                cwd=str(ROOT),
                stdout=log,
                stderr=subprocess.STDOUT,
                check=True,
            )
    require(ARM64_CPIO, "ARM64 login initramfs")
    result = run_gui_login(
        "arm64-gui",
        "bochsrc.arm64-login-initrd.gui",
        console_machine="virt_arm",
        wait_markers=["ARM64-LOGIN-OK", "uid=0(root)"],
        commands=[],
        timeout=300,
    )
    assert "ARM64-LOGIN-OK" in result["uart_text"], result["uart_text"][-2000:]
    assert "uid=0(root)" in result["uart_text"], result["uart_text"][-2000:]
    write_result("arm64-gui", result, ["ARM64-LOGIN-OK", "uid=0(root)"])


def test_gui_loongarch64_login() -> None:
    require_gui()
    require(LOONG_KERNEL, "LoongArch kernel")
    result = run_gui_login(
        "loongarch64-gui",
        "bochsrc.la64-linux.gui",
        console_machine="virt_loong_linux",
        wait_markers=["login:"],
        commands=["id", "echo la64-gui-ok"],
        timeout=300,
        login_user="root",
        login_password="bochs",
        shell_markers=["bochs-la64"],
        gui_markers=["la64-gui-ok"],
    )
    assert "la64-gui-ok" in result["gui_text"], result["gui_text"][-2000:]
    assert "uid=0" in result["uart_text"], result["uart_text"][-2000:]
    write_result("loongarch64-gui", result, ["la64-gui-ok", "uid=0"])


def test_gui_linxisa_login() -> None:
    require_gui()
    require(LINX_KERNEL, "LinxISA kernel")
    require(LINX_INITRD, "LinxISA login initramfs")
    result = run_gui_login(
        "linxisa-gui",
        "bochsrc.linx-linux-login",
        console_machine="virt_linx",
        wait_markers=["login:"],
        commands=["id", "echo linx-gui-ok"],
        timeout=240,
        login_user="root",
        login_password="linx",
        shell_markers=["root@linx"],
        gui_markers=["linx-gui-ok"],
    )
    assert "linx-gui-ok" in result["gui_text"], result["gui_text"][-2000:]
    assert "uid=0" in result["uart_text"], result["uart_text"][-2000:]
    write_result("linxisa-gui", result, ["linx-gui-ok", "uid=0"])
