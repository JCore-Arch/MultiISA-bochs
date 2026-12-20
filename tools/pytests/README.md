# Linux headless + GUI pytest suite

The Linux regression is a pure Python/pytest port of the headless checks in
`test_all.ps1`, plus headless and X11-GUI five-ISA login matrices.

## Setup

```bash
python3 -m venv .venv
.venv/bin/pip install -r tools/pytests/requirements.txt
```

Build the Linux binary first:

```bash
tools/build_linux.sh
```

## Run

Core headless parity (304 checks, no large images):

```bash
.venv/bin/pytest -q tools/pytests
```

Five-ISA headless Linux login matrix (needs `boot.fs/` images, long-running;
RISC-V and x86-64 Debian boots can take several minutes each):

```bash
.venv/bin/pytest -q tools/pytests --run-linux-boot
```

Five-ISA X11 GUI login matrix (needs `DISPLAY` or Xvfb; opens a real Bochs
window, injects X11 key events, decodes the VGA text screen and saves PNGs):

```bash
.venv/bin/pytest -q tools/pytests --run-gui-login
```

Use a specific binary:

```bash
BOCHS_BIN=/path/to/bochs .venv/bin/pytest -q tools/pytests
```

## Artifacts

- Emulator stdout/stderr and debugger command files: `tests/pytest/`
- Headless login stdout/stderr: `tests/pytest/login/`
- GUI screenshots (`*-boot.png`, `*-login.png`, `*-shell.png`) and
  `*-result.txt`: `tests/pytest/gui/`
- Bochs logs and machine consoles: `logs/`

The generated case table lives in `cases_generated.py`.  Regenerate it from
`test_all.ps1` only when the PowerShell suite changes:

```bash
python3 tools/pytests/gen_cases.py
```

## X11 GUI notes

- Configs with `display_library: win32` fall back to `x` on Linux.
- The X11 backend is patched to render the machine text console, resolve
  palette entries without a VGA device, and route keys to
  `bx_machine->host_key()` for non-x86 machines.
- Synthetic keys are sent with `XSendEvent`; XTEST focus is unreliable under
  WSLg.  Screenshots are decoded with the built-in 8x16 VGA font
  (`vga_ocr.py`), so login success is asserted from the window itself.
- For CI, run under `Xvfb :99` and export `DISPLAY=:99`.
