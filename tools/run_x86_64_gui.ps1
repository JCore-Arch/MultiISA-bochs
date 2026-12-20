# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
param([switch]$AutoExit)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path (Join-Path $root 'bochs-3.1'))) { $root = '.' }

$td   = "$root\bochs-3.1\test-debian"
$exe  = Join-Path $root 'bochs-3.1\obj-release\bochs.exe'
$cfg  = "$td\bochsrc.amd64gui"
$tests = "$root\tests"
$logs  = "$root\logs"
New-Item -ItemType Directory -Force -Path $tests, $logs | Out-Null
$serial = "$logs\serial-amd64-gui.txt"
$outf = "$logs\x86-64-gui-stdout.txt"
$errf = "$logs\x86-64-gui-stderr.txt"
$res  = "$tests\x86-64-gui-result.txt"
$shot1 = "$tests\x86-64-gui-1-login.png"
$shot2 = "$tests\x86-64-gui-2-shell.png"
$shot3 = "$tests\x86-64-gui-3-shell-verified.png"

function AddResult($s) { Add-Content -Path $res -Value $s -Encoding UTF8 }

if (Test-Path $res) { Remove-Item $res -Force }
$existing = Get-Process bochs -ErrorAction SilentlyContinue
if ($existing) {
  AddResult ("EXISTING_BOCHS=" + ($existing.Id -join ","))
  exit 1
}
$lock = "$root\boot.fs\amd64-boot\debian-13-nocloud-amd64-test.raw.lock"
if (Test-Path $lock) { Remove-Item $lock -Force }
if (Test-Path $serial) { Remove-Item $serial -Force }
if (Test-Path $outf) { Remove-Item $outf -Force }
if (Test-Path $errf) { Remove-Item $errf -Force }
Remove-Item Env:LINX_BOCHS_UART_CMD -ErrorAction SilentlyContinue
Remove-Item Env:LINX_BOCHS_TIMER_IRQ -ErrorAction SilentlyContinue

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class X64Win {
  public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc cb, IntPtr lParam);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern int GetWindowTextLength(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int n);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string c, string t);
  [DllImport("user32.dll")] public static extern IntPtr PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  public struct RECT { public int L; public int T; public int R; public int B; }
  public static IntPtr FindMain(uint pid) {
    IntPtr found = IntPtr.Zero;
    EnumWindows(delegate(IntPtr h, IntPtr l) {
      uint p; GetWindowThreadProcessId(h, out p);
      if (p == pid && IsWindowVisible(h) && GetWindowTextLength(h) > 0) { found = h; return false; }
      return true;
    }, IntPtr.Zero);
    return found;
  }
}
"@

$scan = @{
  'a'=0x1E; 'b'=0x30; 'c'=0x2E; 'd'=0x20; 'e'=0x12; 'f'=0x21; 'g'=0x22;
  'h'=0x23; 'i'=0x17; 'j'=0x24; 'k'=0x25; 'l'=0x26; 'm'=0x32; 'n'=0x31;
  'o'=0x18; 'p'=0x19; 'q'=0x10; 'r'=0x13; 's'=0x1F; 't'=0x14; 'u'=0x16;
  'v'=0x2F; 'w'=0x11; 'x'=0x2D; 'y'=0x15; 'z'=0x2C;
  '0'=0x0B; '1'=0x02; '2'=0x03; '3'=0x04; '4'=0x05; '5'=0x06; '6'=0x07;
  '7'=0x08; '8'=0x09; '9'=0x0A; ' '=0x39; '-'=0x0C; '.'=0x34; '/'=0x35;
  "`n"=0x1C
}

function TypeKey([string]$ch) {
  $k = $ch.ToLower()
  if ($ch -eq "`r") { $k = "`n" }
  if (-not $scan.ContainsKey($k)) { return }
  $sc = $scan[$k]
  $vk = [int][char]([char]::ToUpper($ch))
  $down = [IntPtr](($sc -shl 16) -bor 1)
  $up   = [IntPtr](($sc -shl 16) -bor 0xC0000001)
  [void][X64Win]::PostMessage($script:hwnd, 0x100, [IntPtr]$vk, $down)
  Start-Sleep -Milliseconds 25
  [void][X64Win]::PostMessage($script:hwnd, 0x101, [IntPtr]$vk, $up)
  Start-Sleep -Milliseconds 25
}

function TypeText([string]$s) {
  foreach ($ch in $s.ToCharArray()) { TypeKey ([string]$ch) }
}

$p = Start-Process -FilePath $exe -ArgumentList '-q','-f',$cfg -PassThru -RedirectStandardOutput $outf -RedirectStandardError $errf
AddResult ("STARTED_PID=" + $p.Id)

$deadline = (Get-Date).AddMinutes(8)
$sawLogin = $false
while ((Get-Date) -lt $deadline) {
  Start-Sleep -Milliseconds 1000
  if (Test-Path $serial) {
    $txt = Get-Content $serial -Raw -ErrorAction SilentlyContinue
    if ($txt -match 'root@bochs') { $sawLogin = $true; break }
    if ($txt -match 'login:\s*$') { $sawLogin = $true; break }
  }
  if ($p.HasExited) { break }
}
AddResult ("SERIAL_LOGIN=" + $sawLogin + " EXITED=" + $p.HasExited)
if (-not $sawLogin -or $p.HasExited) {
  $txt = if (Test-Path $serial) { Get-Content $serial -Raw } else { "" }
  if ($txt.Length -gt 1200) { $txt = $txt.Substring($txt.Length - 1200) }
  AddResult ("TAIL=" + $txt)
  exit 2
}

# find the Bochs window and its SIMWINDOW child
$hwnd = [IntPtr]::Zero
for ($i = 0; $i -lt 30; $i++) {
  $hwnd = [X64Win]::FindMain([uint32]$p.Id)
  if ($hwnd -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 500
}
$sim = [IntPtr]::Zero
if ($hwnd -ne [IntPtr]::Zero) {
  $sim = [X64Win]::FindWindowEx($hwnd, [IntPtr]::Zero, "SIMWINDOW", $null)
  if ($sim -ne [IntPtr]::Zero) { $script:hwnd = $sim } else { $script:hwnd = $hwnd }
  [void][X64Win]::ShowWindow($hwnd, 9)
  [void][X64Win]::SetForegroundWindow($hwnd)
  Start-Sleep -Milliseconds 800
}
AddResult ("MAIN_HWND=" + $hwnd + " SIM_HWND=" + $sim)

function Shot([string]$path) {
  $r = New-Object X64Win+RECT
  [void][X64Win]::GetWindowRect($hwnd, [ref]$r)
  $w = $r.R - $r.L; $h = $r.B - $r.T
  $bmp = New-Object System.Drawing.Bitmap $w, $h
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.CopyFromScreen($r.L, $r.T, 0, 0, (New-Object System.Drawing.Size($w, $h)))
  $g.Dispose()
  $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $bmp.Dispose()
  AddResult ("SHOT=" + $path)
}

Start-Sleep -Seconds 15
Shot $shot1

TypeText "root"
TypeKey "`r"
Start-Sleep -Seconds 4
TypeText "bochs"
TypeKey "`r"
Start-Sleep -Seconds 10
TypeText "uname -a"
TypeKey "`r"
Start-Sleep -Milliseconds 1500
TypeText "echo X86-64-GUI-OK"
TypeKey "`r"
Start-Sleep -Seconds 10
Shot $shot2
Start-Sleep -Seconds 5
Shot $shot3

$txt = Get-Content $serial -Raw
$kern = ($txt -split "`n" | Where-Object { $_ -match 'Linux .*x86_64' } | Select-Object -Last 1)
AddResult ("KERNEL=" + $kern)
$loginOk = $txt -match 'root@bochs'
$cmdOk = $txt -match 'X86-64-GUI-OK'
AddResult ("LOGIN_OK=" + $loginOk)
AddResult ("CMD_OK=" + $cmdOk)
AddResult ("RESULT=" + $(if ($loginOk -and $cmdOk) { "PASS" } else { "FAIL" }))
if ($AutoExit) {
  AddResult ("AUTO_EXIT_PID=" + $p.Id)
  if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
  try { [void]$p.WaitForExit(10000) } catch { }
  exit $(if ($loginOk -and $cmdOk) { 0 } else { 2 })
}
AddResult ("KEEPING_BOCHS_PID=" + $p.Id)
# Keep the GUI window alive for the user; task ends when the window is closed.
$p.WaitForExit()
AddResult ("BOCHS_EXITED_CODE=" + $p.ExitCode)
