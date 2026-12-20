# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""X11 GUI automation for the Linux login matrix.

Bochs' X11 backend renders the machine text console and receives synthetic
key events via XSendEvent (XTEST focus is not reliable under WSLg).  Screenshots
are decoded with the built-in VGA font, so login success is asserted from the
actual GUI window rather than only from the UART log.
"""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import time
from pathlib import Path

from conftest import ARTIFACTS_DIR, BOCHS, CFG_DIR, LOGS_DIR, ROOT, read_text
from vga_ocr import decode_vga_text, find_text

GUI_DIR = ARTIFACTS_DIR / "gui"
GUI_DIR.mkdir(parents=True, exist_ok=True)


def xdisplay():
    from Xlib import display

    return display.Display(os.environ.get("DISPLAY", ":0"))


def snapshot_windows(d) -> set[int]:
    return {w.id for w in d.screen().root.query_tree().children}


def find_bochs_window(d, before_ids: set[int], timeout: float = 30.0):
    from Xlib import X

    root = d.screen().root
    deadline = time.time() + timeout
    while time.time() < deadline:
        for w in root.query_tree().children:
            if w.id in before_ids:
                continue
            try:
                g = w.get_geometry()
                a = w.get_attributes()
                if a.map_state != X.IsViewable or g.width < 100:
                    continue
                children = [
                    c
                    for c in w.query_tree().children
                    if c.get_attributes().map_state == X.IsViewable
                    and c.get_geometry().width > 100
                ]
                return children[0] if children else w
            except Exception:
                continue
        time.sleep(0.2)
    return None


def send_key(d, root, win, name: str) -> None:
    from Xlib import X, XK
    from Xlib.protocol import event

    keysym = XK.string_to_keysym(name)
    keycode = d.keysym_to_keycode(keysym)
    if not keycode:
        return
    for ev in (
        event.KeyPress(
            time=X.CurrentTime, root=root, window=win, same_screen=1,
            child=X.NONE, root_x=0, root_y=0, event_x=0, event_y=0,
            state=0, detail=keycode,
        ),
        event.KeyRelease(
            time=X.CurrentTime, root=root, window=win, same_screen=1,
            child=X.NONE, root_x=0, root_y=0, event_x=0, event_y=0,
            state=0, detail=keycode,
        ),
    ):
        win.send_event(
            ev, event_mask=X.KeyPressMask | X.KeyReleaseMask, propagate=False
        )
    d.sync()
    time.sleep(0.10)


def send_text(d, root, win, text: str) -> None:
    names = {
        " ": "space",
        "-": "minus",
        ".": "period",
        "/": "slash",
        "_": "underscore",
    }
    for ch in text:
        send_key(d, root, win, names.get(ch, ch))


def press_enter(d, root, win) -> None:
    send_key(d, root, win, "Return")


def capture(win, path: Path) -> None:
    from PIL import Image
    from Xlib import X

    g = win.get_geometry()
    image = win.get_image(0, 0, g.width, g.height, X.ZPixmap, 0xFFFFFFFF)
    Image.frombytes("RGB", (g.width, g.height), image.data, "raw", "BGRX").save(path)


def decode(path: Path) -> str:
    return "\n".join(decode_vga_text(path))


def wait_gui_text(win, needles: list[str], timeout: float) -> str:
    probe = GUI_DIR / "_probe.png"
    deadline = time.time() + timeout
    text = ""
    while time.time() < deadline:
        capture(win, probe)
        text = decode(probe)
        if all(needle in text for needle in needles):
            return text
        time.sleep(1.0)
    return text


def clear_stale_image_locks(cfg_path: Path) -> None:
    text = cfg_path.read_text(encoding="utf-8", errors="replace")
    for match in re.finditer(r'path="([^"]+\.raw)"', text):
        image = ROOT / match.group(1)
        lock = Path(str(image) + ".lock")
        if not lock.exists():
            continue
        if shutil.which("fuser"):
            in_use = subprocess.run(
                ["fuser", str(image)], capture_output=True, text=True
            )
        else:
            in_use = subprocess.run(
                ["pgrep", "-x", "bochs"], capture_output=True, text=True
            )
        if in_use.returncode != 0:
            lock.unlink(missing_ok=True)


def start_bochs(name: str, cfg: str, env: dict[str, str] | None = None):
    cfg_path = CFG_DIR / cfg
    clear_stale_image_locks(cfg_path)
    out_path = GUI_DIR / f"{name}.out"
    err_path = GUI_DIR / f"{name}.err"
    out_path.unlink(missing_ok=True)
    err_path.unlink(missing_ok=True)
    proc = subprocess.Popen(
        [str(BOCHS), "-q", "-f", str(cfg_path)],
        cwd=str(ROOT),
        env=env,
        stdin=subprocess.DEVNULL,
        stdout=out_path.open("w", encoding="utf-8", errors="replace"),
        stderr=err_path.open("w", encoding="utf-8", errors="replace"),
        text=True,
    )
    return proc, out_path, err_path


def stop_bochs(proc) -> None:
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=5)
    for stream in (proc.stdout, proc.stderr):
        if stream is not None:
            try:
                stream.close()
            except Exception:
                pass


STALL_TIMEOUT = 180.0
PROGRESS_INTERVAL = 30.0
ANSI_RE = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]|\x1b[A-Za-z]")


def _last_console_line(text: str) -> str:
    cleaned = ANSI_RE.sub("", text).replace("\r", "\n")
    for line in reversed(cleaned.splitlines()):
        stripped = line.strip()
        if stripped:
            return stripped[:120]
    return "(waiting for console output)"


def wait_for_file(
    paths: list[Path],
    markers: list[str],
    timeout: float,
    proc,
    label: str = "gui-boot",
    stall_timeout: float = STALL_TIMEOUT,
) -> str:
    start_ts = time.time()
    deadline = start_ts + timeout
    last_len = 0
    last_growth_ts = start_ts
    next_report_ts = start_ts + PROGRESS_INTERVAL
    text = ""
    while time.time() < deadline:
        now = time.time()
        text = "\n".join(read_text(path) for path in paths)
        if len(text) != last_len:
            last_len = len(text)
            last_growth_ts = now
        if all(marker in text for marker in markers):
            return text
        if "Kernel panic - not syncing:" in text:
            return text
        if proc.poll() is not None:
            break
        if now - last_growth_ts >= stall_timeout:
            print(
                f"\n[{label} +{int(now - start_ts)}s] "
                f"console stalled for {int(stall_timeout)}s "
                f"({last_len} bytes); aborting early",
                flush=True,
            )
            break
        if now >= next_report_ts:
            print(
                f"\n[{label} +{int(now - start_ts)}s] "
                f"{last_len} bytes | {_last_console_line(text)}",
                flush=True,
            )
            next_report_ts = now + PROGRESS_INTERVAL
        time.sleep(1.0)
    return text


def write_result(name: str, result: dict[str, str], markers: list[str]) -> None:
    path = GUI_DIR / f"{name}-result.txt"
    path.write_text(
        "RESULT=PASS\n"
        f"GUI_MARKERS={','.join(markers)}\n"
        f"LOGIN_PNG={result['login_png']}\n"
        f"SHELL_PNG={result['shell_png']}\n"
        f"STDOUT={result['out']}\n"
        f"STDERR={result['err']}\n",
        encoding="utf-8",
    )


def run_gui_login(
    name: str,
    cfg: str,
    console_machine: str | None,
    wait_markers: list[str],
    commands: list[str],
    timeout: float,
    env: dict[str, str] | None = None,
    login_user: str | None = None,
    login_password: str | None = None,
    shell_markers: list[str] | None = None,
    gui_markers: list[str] | None = None,
) -> dict[str, str]:
    """Start a GUI boot, log in with synthetic keys, capture both stages."""
    d = xdisplay()
    root = d.screen().root
    before = snapshot_windows(d)
    if console_machine:
        (LOGS_DIR / f"bochs-console-{console_machine}.log").unlink(missing_ok=True)
    if name.startswith("x86"):
        (LOGS_DIR / "serial-amd64-gui.txt").unlink(missing_ok=True)
    proc, out_path, err_path = start_bochs(name, cfg, env)
    console_path = (
        LOGS_DIR / f"bochs-console-{console_machine}.log"
        if console_machine
        else None
    )
    serial_path = LOGS_DIR / "serial-amd64-gui.txt" if name.startswith("x86") else None
    # UART output is also forwarded to stdout; the machine console file may
    # still hold an unterminated prompt in its stdio buffer.
    watch_paths = [out_path]
    if console_path is not None:
        watch_paths.append(console_path)
    if serial_path is not None:
        watch_paths.append(serial_path)
    try:
        win = find_bochs_window(d, before, timeout=30)
        assert win is not None, f"Bochs GUI window did not appear; see {err_path}"
        capture(win, GUI_DIR / f"{name}-boot.png")
        text = wait_for_file(watch_paths, wait_markers, timeout, proc, label=name)
        assert all(m in text for m in wait_markers), (
            f"{name}: login prompt not reached; tail:\n{text[-3000:]}\n"
            f"artifacts: {out_path} {err_path}"
        )
        capture(win, GUI_DIR / f"{name}-login.png")
        if login_user:
            send_text(d, root, win, login_user)
            press_enter(d, root, win)
            if login_password is not None:
                password_screen = wait_gui_text(win, ["Password:"], 60)
                assert "Password:" in password_screen, (
                    f"{name}: password prompt not reached; screen:\n{password_screen}"
                )
        if login_password:
            send_text(d, root, win, login_password)
            press_enter(d, root, win)
            shell_screen = wait_gui_text(win, shell_markers or ["root@"], 90)
            assert all(marker in shell_screen for marker in (shell_markers or ["root@"])), (
                f"{name}: shell prompt not reached after login; screen:\n{shell_screen}"
            )
        elif commands:
            # Auto-login images: wait for the actual GUI shell prompt before
            # sending commands (the UART marker may arrive earlier).
            shell_screen = wait_gui_text(win, shell_markers or ["root@"], 90)
            assert all(marker in shell_screen for marker in (shell_markers or ["root@"])), (
                f"{name}: shell prompt not reached; screen:\n{shell_screen}"
            )
        for command in commands:
            send_text(d, root, win, command)
            press_enter(d, root, win)
            time.sleep(1.5)
        if gui_markers:
            wait_gui_text(win, gui_markers, 60)
        time.sleep(2)
        capture(win, GUI_DIR / f"{name}-shell.png")
        gui_text = decode(GUI_DIR / f"{name}-shell.png")
        uart_text = "\n".join(read_text(path) for path in watch_paths)
        return {
            "gui_text": gui_text,
            "uart_text": uart_text,
            "out": str(out_path),
            "err": str(err_path),
            "login_png": str(GUI_DIR / f"{name}-login.png"),
            "shell_png": str(GUI_DIR / f"{name}-shell.png"),
        }
    finally:
        stop_bochs(proc)
        d.close()
