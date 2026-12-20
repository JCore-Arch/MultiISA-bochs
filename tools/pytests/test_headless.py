# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""Linux core regression suite (299 generated checks + bus/caps check + 4 snapshot continuation checks = 304 checks)."""

from __future__ import annotations

import re
import subprocess

import pytest

import cases_generated as cases
from conftest import (
    BOCHS,
    CFG_DIR,
    CHECK_IDS,
    MARKER_IDS,
    ROOT,
    SELF_IDS,
    failure_detail,
    get_result,
)


def test_build() -> None:
    assert BOCHS.is_file(), f"missing bochs binary: {BOCHS}"


@pytest.mark.parametrize("check", cases.CHECKS, ids=CHECK_IDS)
def test_check(check: dict, run_cache: dict) -> None:
    result = get_result(check["group"], run_cache)
    if check["regex"]:
        ok = re.search(
            check["pattern"], result.text, re.IGNORECASE | re.MULTILINE
        ) is not None
    else:
        ok = check["pattern"] in result.text
    assert ok, failure_detail(check, result)


@pytest.mark.parametrize("case", cases.SELF_CHECKS, ids=SELF_IDS)
def test_self(case: dict, run_cache: dict) -> None:
    result = get_result(case["group"], run_cache)
    checks = {
        "halted": "ISA stopped (halted)" in result.text,
        "marker": case["marker"] in result.console,
        "extra": (not case["extra"]) or (case["extra"] in result.console),
    }
    assert all(checks.values()), (
        f"self-test {case['name']} failed: {checks}\n"
        + failure_detail(
            {
                "name": f"self-test/{case['name']}",
                "group": case["group"],
                "pattern": case["marker"],
                "regex": False,
            },
            result,
        )
    )


@pytest.mark.parametrize("case", cases.MARKER_CHECKS, ids=MARKER_IDS)
def test_marker(case: dict, run_cache: dict) -> None:
    result = get_result(case["group"], run_cache)
    ok = case["marker"] in result.combined
    assert ok, failure_detail(
        {
            "name": f"machine/{case['name']}",
            "group": case["group"],
            "pattern": case["marker"],
            "regex": False,
        },
        result,
    )


def test_info_device_bus_and_caps() -> None:
    """The debugger must enumerate MMIO regions and platform capabilities."""
    proc = subprocess.run(
        [str(BOCHS), "-q", "-f", str(CFG_DIR / "bochsrc.arm64"), "-dbg"],
        cwd=str(ROOT),
        input='info device bus\ninfo device bus "selftest"\ninfo device caps\nq\n',
        capture_output=True,
        text=True,
        timeout=60,
    )
    out = proc.stdout + proc.stderr
    assert "device bus: 4 regions" in out, out[-4000:]
    for needle in (
        "gic-dist",
        "gic-cpu",
        "uart",
        "virtio-blk",
        "0x00000000_08000000",
        "0x00000000_08010000",
        "0x00000000_09000000",
        "0x00000000_0a000000",
        "caps: 3",
        "  psci",
        "  timer",
        "  irq-controller",
        "bus selftest: PASS",
    ):
        assert needle in out, out[-4000:]


def _snapshot_run(cfg: str, script: str) -> str:
    proc = subprocess.run(
        [str(BOCHS), "-q", "-f", str(CFG_DIR / cfg), "-dbg"],
        cwd=str(ROOT),
        input=script,
        capture_output=True,
        text=True,
        timeout=180,
    )
    return proc.stdout + proc.stderr


def _snapshot_state(out: str) -> tuple[str, str]:
    pc = re.findall(r"^(?:<bochs:\d+>\s*)?pc\s+=\s+(0x[0-9a-f_]+)", out, re.M)
    crc = re.findall(r"^(?:<bochs:\d+>\s*)?(0x[0-9a-f]{8})\s*$", out, re.M)
    assert pc and crc, out[-4000:]
    return pc[-1], crc[-1]


@pytest.mark.parametrize(
    ("cfg", "lo", "hi"),
    [
        ("bochsrc.riscv", "0x80000000", "0x80001000"),
        ("bochsrc.arm64", "0x40000000", "0x40001000"),
        ("bochsrc.debug.loongarch", "0x80000000", "0x80001000"),
        ("bochsrc.linx.nogui", "0x0", "0x1000"),
    ],
)
def test_snapshot_continuation(tmp_path, cfg: str, lo: str, hi: str) -> None:
    """Restored execution must match an uninterrupted run."""
    snap = tmp_path / "state.snap"
    tail = f"r\ncrc {lo} {hi}\nq\n"

    uninterrupted = _snapshot_run(cfg, "s 100\ns 100\n" + tail)
    saved = _snapshot_run(
        cfg,
        f's 100\nsnapshot "save" "{snap}"\ns 100\n' + tail,
    )
    restored = _snapshot_run(
        cfg,
        f'snapshot "load" "{snap}"\ns 100\n' + tail,
    )

    assert snap.is_file() and snap.stat().st_size > 0
    assert _snapshot_state(saved) == _snapshot_state(uninterrupted)
    assert _snapshot_state(restored) == _snapshot_state(uninterrupted)
