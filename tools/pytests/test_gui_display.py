# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""Linux GUI display/backend smoke tests.

These tests boot tiny x86 payloads that paint a known pattern, then read the
actual X11 window pixels back.  They cover the two rendering paths that the
login matrix does not exercise directly:

* legacy VGA mode 13h (8-bit tiles, text -> graphics transition)
* Bochs VBE 640x480x32 (new graphics API / in-place tiles)

Both the X11 and SDL2 display backends are exercised.  A synthetic Expose
is sent after clearing the window to verify that the VGA path repaints
itself; a separate OpenSBI boot checks the non-x86 machine text console
Expose path.
"""

from __future__ import annotations

import os
import time

import pytest

from conftest import ARTIFACTS_DIR, CFG_DIR, LOGS_DIR
from display_payloads import VBE32_BOOT, VGA13_BOOT, boot_image
from gui_harness import (
    capture,
    find_bochs_window,
    snapshot_windows,
    start_bochs,
    stop_bochs,
    wait_for_file,
    xdisplay,
)
from vga_ocr import decode_vga_text

pytestmark = pytest.mark.gui

DISPLAY_DIR = ARTIFACTS_DIR / "display"
DISPLAY_DIR.mkdir(parents=True, exist_ok=True)


def require_gui() -> None:
    pytest.importorskip("PIL")
    pytest.importorskip("Xlib")
    if not os.environ.get("DISPLAY"):
        pytest.skip("DISPLAY is not set; use Xvfb or a native X server")


def _make_case(name: str, payload: bytes, library: str):
    image = DISPLAY_DIR / f"{name}.img"
    image.write_bytes(boot_image(payload))
    cfg = DISPLAY_DIR / f"bochsrc.{name}"
    cfg.write_text(
        f"""megs: 32
romimage: file="bochs-3.1/bios/BIOS-bochs-latest"
vgaromimage: file="bochs-3.1/bios/VGABIOS-lgpl/VGABIOS-lgpl-latest.bin"
floppya: 1_44="tests/pytest/display/{name}.img", status=inserted
boot: a
vga: extension=vbe, update_freq=10
display_library: {library}
log: logs/bochsout-display-{name}.txt
panic: action=fatal
error: action=report
info: action=report
debug: action=ignore
""",
        encoding="ascii",
    )
    return cfg


def _colors(image: Image.Image) -> dict[tuple[int, int, int], int]:
    raw = image.getcolors(image.width * image.height) or []
    return {color: count for count, color in raw}


def _vga13_pattern(image: Image.Image) -> bool:
    colors = _colors(image)
    return (
        colors.get((168, 0, 0), 0) >= 100_000
        and colors.get((0, 168, 0), 0) >= 60_000
        and colors.get((252, 252, 252), 0) >= 60_000
    )


def _vbe32_pattern(image: Image.Image) -> bool:
    colors = _colors(image)
    return (
        colors.get((255, 0, 0), 0) >= 150_000
        and colors.get((0, 255, 0), 0) >= 70_000
        and colors.get((255, 255, 255), 0) >= 70_000
    )


def _wait_pattern(win, png, predicate, timeout: float = 90.0) -> Image.Image:
    from PIL import Image

    deadline = time.time() + timeout
    image = None
    while time.time() < deadline:
        capture(win, png)
        image = Image.open(png).convert("RGB")
        if predicate(image):
            return image
        time.sleep(0.5)
    assert image is not None
    return image


def _run_pattern(name: str, payload: bytes, library: str, predicate):
    require_gui()

    cfg = _make_case(name, payload, library)
    d = xdisplay()
    root = d.screen().root
    before = snapshot_windows(d)
    proc, out_path, err_path = start_bochs(name, str(cfg))
    try:
        win = find_bochs_window(d, before, timeout=30)
        assert win is not None, f"Bochs {library} window did not appear; see {err_path}"
        png = DISPLAY_DIR / f"{name}.png"
        image = _wait_pattern(win, png, predicate)
        assert predicate(image), (
            f"{name}: display pattern not painted; artifacts {png} {out_path} {err_path}"
        )
        return d, win, image, png, err_path, proc
    except Exception:
        stop_bochs(proc)
        d.close()
        raise


def _expose_and_repaint(d, win, png, predicate) -> None:
    """Clear the X window and ask Bochs to repaint it via Expose."""
    from Xlib import X
    from Xlib.protocol import event

    geometry = win.get_geometry()
    win.clear_area(0, 0, geometry.width, geometry.height, False)
    d.sync()
    time.sleep(0.3)
    win.send_event(
        event.Expose(
            window=win,
            x=0,
            y=0,
            width=geometry.width,
            height=geometry.height,
            count=0,
        ),
        event_mask=X.ExposureMask,
        propagate=False,
    )
    d.sync()
    image = _wait_pattern(win, png, predicate, timeout=15.0)
    assert predicate(image), f"display did not repaint after Expose: {png}"


@pytest.mark.parametrize("library", ["x", "sdl2"])
def test_gui_vga13_graphics(library: str) -> None:
    name = f"vga13-{library}"
    d, win, image, png, err, proc = _run_pattern(
        name, VGA13_BOOT, library, _vga13_pattern
    )
    try:
        geometry = win.get_geometry()
        assert (geometry.width, geometry.height) == (640, 450), (
            f"{name}: expected 640x450 VGA window, got {geometry.width}x{geometry.height}"
        )
        # Header bar occupies the first 32 pixels; content starts below it.
        assert image.getpixel((0, 32)) == (168, 0, 0)
        assert image.getpixel((320, 100)) == (168, 0, 0)
        assert image.getpixel((0, 232)) == (0, 168, 0)
        assert image.getpixel((320, 232)) == (252, 252, 252)
        if library == "x":
            _expose_and_repaint(d, win, png, _vga13_pattern)
    finally:
        stop_bochs(proc)
        d.close()


@pytest.mark.parametrize("library", ["x", "sdl2"])
def test_gui_vbe32_graphics(library: str) -> None:
    name = f"vbe32-{library}"
    d, win, image, png, err, proc = _run_pattern(
        name, VBE32_BOOT, library, _vbe32_pattern
    )
    try:
        geometry = win.get_geometry()
        assert (geometry.width, geometry.height) == (640, 530), (
            f"{name}: expected 640x530 VBE window, got {geometry.width}x{geometry.height}"
        )
        assert image.getpixel((0, 32)) == (255, 0, 0)
        assert image.getpixel((320, 100)) == (255, 0, 0)
        assert image.getpixel((0, 272)) == (0, 255, 0)
        assert image.getpixel((320, 272)) == (255, 255, 255)
        if library == "x":
            _expose_and_repaint(d, win, png, _vbe32_pattern)
    finally:
        stop_bochs(proc)
        d.close()


def test_gui_machine_console_expose() -> None:
    """Non-x86 text consoles have no framebuffer; Expose must repaint cells."""
    require_gui()
    from Xlib import X
    from Xlib.protocol import event

    cfg = CFG_DIR / "bochsrc.opensbi-payload-gui"
    console = LOGS_DIR / "bochs-console-virt_riscv.log"
    console.unlink(missing_ok=True)
    d = xdisplay()
    before = snapshot_windows(d)
    proc, out_path, err_path = start_bochs("console-expose", str(cfg))
    try:
        win = find_bochs_window(d, before, timeout=30)
        assert win is not None, f"Bochs console window did not appear; see {err_path}"
        text = wait_for_file(
            [out_path, console], ["SBI CONSOLE OK"], timeout=30, proc=proc
        )
        assert "SBI CONSOLE OK" in text, (
            f"OpenSBI console output not reached; tail:\n{text[-2000:]}"
        )
        time.sleep(1.0)
        before_png = ARTIFACTS_DIR / "display" / "console-before.png"
        capture(win, before_png)
        before_ocr = "\n".join(decode_vga_text(before_png))
        assert "SBI CONSOLE OK" in before_ocr, before_ocr[-1000:]

        geometry = win.get_geometry()
        win.clear_area(0, 0, geometry.width, geometry.height, False)
        d.sync()
        time.sleep(0.3)
        win.send_event(
            event.Expose(
                window=win,
                x=0,
                y=0,
                width=geometry.width,
                height=geometry.height,
                count=0,
            ),
            event_mask=X.ExposureMask,
            propagate=False,
        )
        d.sync()
        time.sleep(1.5)
        after_png = ARTIFACTS_DIR / "display" / "console-after.png"
        capture(win, after_png)
        after_ocr = "\n".join(decode_vga_text(after_png))
        assert "SBI CONSOLE OK" in after_ocr, after_ocr[-1000:]
    finally:
        stop_bochs(proc)
        d.close()
