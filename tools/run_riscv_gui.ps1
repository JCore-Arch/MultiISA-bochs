# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
param([switch]$AutoExit)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path (Join-Path $root 'bochs-3.1'))) { $root = '.' }

$td   = "$root\bochs-3.1\test-debian"
$exe  = Join-Path $root 'bochs-3.1\obj-release\bochs.exe'
$cfg  = "$td\bochsrc.riscv13login"
$tests = "$root\tests"
$logs  = "$root\logs"
New-Item -ItemType Directory -Force -Path $tests, $logs | Out-Null
$console = "$logs\bochs-console-virt_riscv.log"
$consoleLogin = "$logs\bochs-console-riscv-login.log"
$outf = "$logs\riscv-gui-stdout.txt"
$errf = "$logs\riscv-gui-stderr.txt"
$res  = "$tests\riscv-gui-result.txt"
$shot1 = "$tests\riscv-gui-1-systemd.png"
$shot2 = "$tests\riscv-gui-2-shell.png"
$shot3 = "$tests\riscv-gui-3-cmds.png"
$lockf = "$root\boot.fs\riscv-boot\debian-13-nocloud-riscv64-test.raw.lock"

function AddLog($s) { Add-Content -Path $res -Value $s -Encoding UTF8 }

function Read-Shared([string]$path) {
  if (-not (Test-Path $path)) { return '' }
  try {
    $fs = [System.IO.File]::Open($path, 'Open', 'Read', 'ReadWrite')
    $sr = New-Object System.IO.StreamReader($fs)
    $t = $sr.ReadToEnd()
    $sr.Close(); $fs.Close()
    return $t
  } catch { return '' }
}

# The kernel console is mirrored to both the machine console log and the
# Bochs stdout log; read both so prompts are never missed due to buffering.
function Read-Logs {
  return (Read-Shared $console) + "`n" + (Read-Shared $outf)
}
if (Test-Path $res) { Remove-Item $res -Force }
if (Test-Path $lockf) { AddLog "RISCV_IMAGE_LOCKED"; exit 1 }
if (Test-Path $console) { Remove-Item $console -Force }
if (Test-Path $consoleLogin) { Remove-Item $consoleLogin -Force }
if (Test-Path $outf) { Remove-Item $outf -Force }
if (Test-Path $errf) { Remove-Item $errf -Force }

Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class RvWin {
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

function SendKey([string]$ch) {
  $k = $ch.ToLower()
  if ($ch -eq "`r") { $k = "`n" }
  if (-not $scan.ContainsKey($k)) { return }
  $sc = $scan[$k]
  $vk = [int][char]([char]::ToUpper($ch))
  $down = [IntPtr](($sc -shl 16) -bor 1)
  $up   = [IntPtr](($sc -shl 16) -bor 0xC0000001)
  [void][RvWin]::PostMessage($script:hwnd, 0x100, [IntPtr]$vk, $down)
  Start-Sleep -Milliseconds 30
  [void][RvWin]::PostMessage($script:hwnd, 0x101, [IntPtr]$vk, $up)
  Start-Sleep -Milliseconds 30
}

function SendText([string]$s) {
  foreach ($ch in $s.ToCharArray()) { SendKey ([string]$ch) }
}

function ShotWin([string]$path) {
  $r = New-Object RvWin+RECT
  [void][RvWin]::GetWindowRect($script:hwnd, [ref]$r)
  $w = $r.R - $r.L; $h = $r.B - $r.T
  if ($w -gt 0 -and $h -gt 0) {
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($r.L, $r.T, 0, 0, (New-Object System.Drawing.Size($w, $h)))
    $g.Dispose()
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    AddLog ("SHOT=" + $path)
  }
}

$p = Start-Process -FilePath $exe -ArgumentList '-q','-f',$cfg -PassThru -WorkingDirectory $root -RedirectStandardOutput $outf -RedirectStandardError $errf
AddLog ("STARTED_PID=" + $p.Id)
$script:hwnd = [IntPtr]::Zero

# Stage 1: kernel/initramfs/systemd
$marker1 = ""
$deadline = (Get-Date).AddMinutes(25)
while ((Get-Date) -lt $deadline) {
  Start-Sleep -Seconds 3
  if (Test-Path $console) {
    $txt = Read-Logs
    if ($txt -match 'Welcome to Debian') { $marker1 = "WELCOME_DEBIAN"; break }
    if ($txt -match 'systemd\[1\]') { $marker1 = "SYSTEMD"; break }
    if ($txt -match 'root@bochs') { $marker1 = "SHELL"; break }
    if ($txt -match 'Kernel panic') { $marker1 = "KERNEL_PANIC"; break }
  }
  if ($p.HasExited) { $marker1 = "EXITED"; break }
}
AddLog ("STAGE1=" + $marker1)

for ($i = 0; $i -lt 20; $i++) {
  $script:hwnd = [RvWin]::FindMain([uint32]$p.Id)
  if ($script:hwnd -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 500
}
$sim = [IntPtr]::Zero
if ($script:hwnd -ne [IntPtr]::Zero) {
  $main = $script:hwnd
  $sim = [RvWin]::FindWindowEx($main, [IntPtr]::Zero, "SIMWINDOW", $null)
  if ($sim -ne [IntPtr]::Zero) { $script:hwnd = $sim }
  [void][RvWin]::ShowWindow($main, 9)
  [void][RvWin]::SetForegroundWindow($main)
  Start-Sleep -Milliseconds 1000
}
AddLog ("MAIN=" + $script:hwnd + " SIM=" + $sim)
ShotWin $shot1

# Stage 2: autologin root shell (or login prompt)
$marker2 = ""
if ($marker1 -eq "SHELL") { $marker2 = "SHELL" }
$deadline2 = (Get-Date).AddMinutes(20)
while ($marker2 -eq "" -and (Get-Date) -lt $deadline2) {
  Start-Sleep -Seconds 3
  if (Test-Path $console) {
    $txt = Read-Logs
    if ($txt -match 'root@bochs') { $marker2 = "SHELL"; break }
    if ($txt -match 'Kernel panic') { $marker2 = "KERNEL_PANIC"; break }
  }
  if ($p.HasExited) { $marker2 = "EXITED"; break }
}
AddLog ("STAGE2=" + $marker2)
if ($marker2 -eq "SHELL" -or $marker2 -eq "LOGIN") {
  Start-Sleep -Seconds 2
  ShotWin $shot2
  $beforeC = 0
  $beforeO = 0
  if (Test-Path $console) { $beforeC = (Get-Item $console).Length }
  if (Test-Path $outf) { $beforeO = (Get-Item $outf).Length }
  SendText "uname -a"
  SendKey "`r"
  Start-Sleep -Seconds 1
  SendText "echo riscv-gui-ok"
  SendKey "`r"
  Start-Sleep -Seconds 5
  ShotWin $shot3
  $afterC = Read-Shared $console
  $afterO = Read-Shared $outf
  $newTxt = ""
  if ($afterC.Length -gt $beforeC) { $newTxt += $afterC.Substring($beforeC) }
  if ($afterO.Length -gt $beforeO) { $newTxt += $afterO.Substring($beforeO) }
  $cmdOk = $newTxt -match 'riscv64'
  $loginOk = ($marker2 -eq "SHELL")
  AddLog ("LOGIN_OK=" + $loginOk)
  AddLog ("CMD_OK=" + $cmdOk)
  AddLog ("RESULT=" + $(if ($loginOk) { "PASS" } else { "FAIL" }))
}

if (Test-Path $console) {
  $txt = Read-Logs
  Copy-Item $console $consoleLogin -Force
  AddLog ("EVIDENCE_CONSOLE=" + $consoleLogin)
  if ($txt.Length -gt 3000) { $txt = $txt.Substring($txt.Length - 3000) }
  AddLog ("CONSOLE_TAIL=" + $txt)
}
AddLog ("KEEPING_BOCHS_PID=" + $p.Id)
if ($AutoExit) {
  AddLog ("AUTO_EXIT_PID=" + $p.Id)
  if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
  try { [void]$p.WaitForExit(10000) } catch { }
  exit $(if ($loginOk) { 0 } else { 1 })
}
$p.WaitForExit()
AddLog ("BOCHS_EXITED_CODE=" + $p.ExitCode)
