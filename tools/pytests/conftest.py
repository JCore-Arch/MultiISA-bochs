# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""Shared pytest harness for the Linux headless regression.

All emulator runs are stored under ``tests/pytest``.  Bochs' own logs stay
under ``logs`` because the bochsrc files and the machine console logger
already write there.
"""

from __future__ import annotations

import os
import re
import struct
import subprocess
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path

import pytest

import cases_generated as cases

ROOT = Path(__file__).resolve().parents[2]
CFG_DIR = ROOT / "bochs-3.1" / "test-debian"
TESTS_DIR = ROOT / "tests"
ARTIFACTS_DIR = TESTS_DIR / "pytest"
LOGIN_DIR = ARTIFACTS_DIR / "login"
LOGS_DIR = ROOT / "logs"

for directory in (TESTS_DIR, ARTIFACTS_DIR, LOGIN_DIR, LOGS_DIR):
    directory.mkdir(parents=True, exist_ok=True)

SYMTEST_ELF = TESTS_DIR / "symtest-linx64.elf"


def write_symtest_elf(path: Path) -> None:
    """Write a minimal ELF64 image carrying one start_kernel symbol."""
    text = b"\x00" * 16
    strtab = b"\x00start_kernel\x00"
    shstrtab = b"\x00.text\x00.symtab\x00.strtab\x00.shstrtab\x00"
    symtab = bytes(24) + struct.pack(
        "<IBBHQQ", 1, 0x12, 0, 1, 0xFFFFFFFF80010000, 16
    )

    ehsize, phentsize, shentsize = 64, 56, 64
    phnum, shnum = 2, 5
    phoff = ehsize
    text_off = phoff + phnum * phentsize
    symtab_off = text_off + len(text)
    strtab_off = symtab_off + len(symtab)
    shstrtab_off = strtab_off + len(strtab)
    shoff = (shstrtab_off + len(shstrtab) + 7) & ~7

    ehdr = struct.pack(
        "<16sHHIQQQIHHHHHH",
        b"\x7fELF\x02\x01\x01" + bytes(9),
        2,
        233,
        1,
        0xFFFFFFFF80010000,
        phoff,
        shoff,
        0,
        ehsize,
        phentsize,
        phnum,
        shentsize,
        shnum,
        4,
    )
    phdrs = struct.pack("<IIQQQQQQ", 0, 4, 0, 0, 0, 0, 0, 0)
    phdrs += struct.pack(
        "<IIQQQQQQ",
        1,
        5,
        text_off,
        0xFFFFFFFF80010000,
        0xFFFFFFFF80010000,
        len(text),
        len(text),
        8,
    )

    def shdr(name, typ, flags, addr, off, size, link, info, align, entsize):
        return struct.pack(
            "<IIQQQQIIQQ", name, typ, flags, addr, off, size,
            link, info, align, entsize,
        )

    shdrs = bytes(64)
    shdrs += shdr(1, 1, 6, 0xFFFFFFFF80010000, text_off, len(text), 0, 0, 16, 0)
    shdrs += shdr(7, 2, 0, 0, symtab_off, len(symtab), 3, 1, 8, 24)
    shdrs += shdr(15, 3, 0, 0, strtab_off, len(strtab), 0, 0, 1, 0)
    shdrs += shdr(23, 3, 0, 0, shstrtab_off, len(shstrtab), 0, 0, 1, 0)

    image = ehdr + phdrs + text + symtab + strtab + shstrtab
    image = image.ljust(shoff, b"\x00") + shdrs
    path.write_bytes(image)


write_symtest_elf(SYMTEST_ELF)


def pytest_addoption(parser) -> None:
    parser.addoption(
        "--run-linux-boot",
        action="store_true",
        default=False,
        help="run the five-ISA headless Linux login matrix (large images)",
    )
    parser.addoption(
        "--run-gui-login",
        action="store_true",
        default=False,
        help="run the five-ISA GUI login and display backend matrix "
             "(needs DISPLAY/Xvfb)",
    )


def pytest_collection_modifyitems(config, items) -> None:
    if not config.getoption("--run-linux-boot"):
        skip = pytest.mark.skip(
            reason="use --run-linux-boot to run the large-image login matrix"
        )
        for item in items:
            if "linux_boot" in item.keywords:
                item.add_marker(skip)
    if not config.getoption("--run-gui-login"):
        skip = pytest.mark.skip(
            reason="use --run-gui-login to run the GUI login/display matrix"
        )
        for item in items:
            if "gui" in item.keywords:
                item.add_marker(skip)


def find_bochs() -> Path:
    env = os.environ.get("BOCHS_BIN")
    names = ["bochs.exe", "bochs"] if os.name == "nt" else ["bochs", "bochs.exe"]
    candidates: list[Path] = []
    if env:
        candidates.append(Path(env))
    candidates.extend(
        [
            ROOT / "build-linux" / "bochs",
            ROOT / "bochs-3.1" / "obj-release" / "bochs.exe",
            ROOT / "bochs-3.1" / "obj-release" / "bochs",
        ]
    )
    for candidate in candidates:
        if candidate.is_file():
            return candidate
    # Keep a deterministic path in the failure message.
    return ROOT / "build-linux" / names[0]


BOCHS = find_bochs()


@dataclass
class RunResult:
    tag: str
    stdout: str
    stderr: str
    console: str
    timed_out: bool
    returncode: int | None

    @property
    def text(self) -> str:
        return self.stdout + "\n" + self.stderr

    @property
    def combined(self) -> str:
        return self.text + "\n" + self.console


def read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except FileNotFoundError:
        return ""


def run_group(tag: str, group: dict) -> RunResult:
    """Run one bochsrc/command-list group and keep its artifacts."""
    cfg = CFG_DIR / group["cfg"]
    out_path = ARTIFACTS_DIR / f"test-{tag}.out"
    err_path = ARTIFACTS_DIR / f"test-{tag}.err"
    cmd_path = ARTIFACTS_DIR / f"test-{tag}.cmds.txt"
    console_path = (
        LOGS_DIR / f"bochs-console-{group['console']}.log"
        if group.get("console")
        else None
    )

    for path in (out_path, err_path, cmd_path):
        path.unlink(missing_ok=True)
    if console_path is not None:
        console_path.unlink(missing_ok=True)

    argv = [str(BOCHS), "-q", "-f", str(cfg)]
    if group["dbg"]:
        argv.append("-dbg")

    stdin = None
    if group["dbg"]:
        cmd_path.write_text("\n".join(group["cmds"]) + "\n", encoding="ascii")
        stdin = open(cmd_path, "r", encoding="ascii")

    timed_out = False
    try:
        with out_path.open("w", encoding="utf-8", errors="replace") as out_f, \
             err_path.open("w", encoding="utf-8", errors="replace") as err_f:
            proc = subprocess.Popen(
                argv,
                cwd=str(ROOT),
                stdin=stdin if stdin is not None else subprocess.DEVNULL,
                stdout=out_f,
                stderr=err_f,
                text=True,
            )
            try:
                proc.communicate(timeout=group["timeout"])
            except subprocess.TimeoutExpired:
                timed_out = True
                proc.kill()
                proc.communicate()
    finally:
        if stdin is not None:
            stdin.close()

    console = read_text(console_path) if console_path is not None else ""
    return RunResult(
        tag=tag,
        stdout=read_text(out_path),
        stderr=read_text(err_path),
        console=console,
        timed_out=timed_out,
        returncode=proc.returncode,
    )


@pytest.fixture(scope="session")
def run_cache() -> dict[str, RunResult]:
    return {}


def get_result(tag: str, cache: dict[str, RunResult]) -> RunResult:
    if tag not in cache:
        cache[tag] = run_group(tag, cases.GROUPS[tag])
    return cache[tag]


def failure_detail(check: dict, result: RunResult) -> str:
    tail = result.combined[-6000:]
    return (
        f"\ncheck: {check['name']}\n"
        f"group: {check['group']}  timed_out={result.timed_out} "
        f"rc={result.returncode}\n"
        f"pattern: {check['pattern']!r} regex={check['regex']}\n"
        f"--- output tail ---\n{tail}\n"
        f"--- artifacts ---\n"
        f"{ARTIFACTS_DIR / ('test-' + check['group'] + '.out')}\n"
        f"{ARTIFACTS_DIR / ('test-' + check['group'] + '.err')}\n"
        f"{ARTIFACTS_DIR / ('test-' + check['group'] + '.cmds.txt')}\n"
    )


def pytest_sessionfinish(session, exitstatus) -> None:
    stamp = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    line = (
        f"{stamp} | exit={exitstatus} | collected={session.testscollected} "
        f"| bochs={BOCHS}\n"
    )
    for path in (TESTS_DIR / "linux-pytest-summary.txt",
                 ARTIFACTS_DIR / "summary.txt"):
        with path.open("a", encoding="utf-8") as fp:
            fp.write(line)
    # Keep the repository root clean: the machine layer may fall back to the
    # working directory for its console/DTB outputs.
    for pattern in ("bochs-console-*.log", "bochsout-*.txt"):
        for path in ROOT.glob(pattern):
            path.replace(LOGS_DIR / path.name)
    fdt = ROOT / "fdt-virt-arm.dtb"
    if fdt.exists():
        fdt.replace(ARTIFACTS_DIR / fdt.name)


CHECK_IDS = [check["name"] for check in cases.CHECKS]
SELF_IDS = [check["name"] for check in cases.SELF_CHECKS]
MARKER_IDS = [check["name"] for check in cases.MARKER_CHECKS]

PYTEST_CASE_COUNT = (
    len(cases.CHECKS) + len(cases.SELF_CHECKS) + len(cases.MARKER_CHECKS) + 1
)
assert PYTEST_CASE_COUNT == 299, PYTEST_CASE_COUNT
