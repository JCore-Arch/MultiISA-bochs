# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
param([switch]$AutoExit)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path (Join-Path $root 'bochs-3.1'))) { $root = '.' }

$td   = "$root\bochs-3.1\test-debian"
$exe  = Join-Path $root 'bochs-3.1\obj-release\bochs.exe'
$cfg  = "$td\bochsrc.la64-linux.gui"
$tests = "$root\tests"
$logs  = "$root\logs"
New-Item -ItemType Directory -Force -Path $tests, $logs | Out-Null
$console = "$logs\bochs-console-virt_loong_linux.log"
$consoleLogin = "$logs\bochs-console-loongarch-login.log"
$outf = "$logs\la64-gui-stdout.txt"
$errf = "$logs\la64-gui-stderr.txt"
$res  = "$tests\la64-gui-result.txt"
$shot1 = "$tests\la64-gui-1-login.png"
$shot2 = "$tests\la64-gui-2-shell.png"
$shot3 = "$tests\la64-gui-3-cmds.png"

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

function Read-Logs {
  return (Read-Shared $console) + "`n" + (Read-Shared $outf)
}
if (Test-Path $res) { Remove-Item $res -Force }
if (Test-Path $console) { Remove-Item $console -Force }
if (Test-Path $consoleLogin) { Remove-Item $consoleLogin -Force }
if (Test-Path $outf) { Remove-Item $outf -Force }
if (Test-Path $errf) { Remove-Item $errf -Force }

Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class LaWin {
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
  [void][LaWin]::PostMessage($script:hwnd, 0x100, [IntPtr]$vk, $down)
  Start-Sleep -Milliseconds 30
  [void][LaWin]::PostMessage($script:hwnd, 0x101, [IntPtr]$vk, $up)
  Start-Sleep -Milliseconds 30
}

function SendText([string]$s) {
  foreach ($ch in $s.ToCharArray()) { SendKey ([string]$ch) }
}

function ShotWin([string]$path) {
  $r = New-Object LaWin+RECT
  [void][LaWin]::GetWindowRect($script:hwnd, [ref]$r)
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

$deadline = (Get-Date).AddMinutes(8)
$marker = ""
while ((Get-Date) -lt $deadline) {
  Start-Sleep -Milliseconds 1000
  if (Test-Path $console) {
    $txt = Read-Logs
    if ($txt -match 'BOCHS-LA64-LOGIN') { $marker = "LOGIN_INIT"; break }
    if ($txt -match 'bochs-la64 #') { $marker = "SHELL"; break }
    if ($txt -match 'login:') { $marker = "LOGIN"; break }
    if ($txt -match 'Kernel panic') { $marker = "KERNEL_PANIC"; break }
  }
  if ($p.HasExited) { $marker = "EXITED"; break }
}
AddLog ("MARKER=" + $marker)

for ($i = 0; $i -lt 20; $i++) {
  $script:hwnd = [LaWin]::FindMain([uint32]$p.Id)
  if ($script:hwnd -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 500
}
$sim = [IntPtr]::Zero
if ($script:hwnd -ne [IntPtr]::Zero) {
  $main = $script:hwnd
  $sim = [LaWin]::FindWindowEx($main, [IntPtr]::Zero, "SIMWINDOW", $null)
  if ($sim -ne [IntPtr]::Zero) { $script:hwnd = $sim }
  [void][LaWin]::ShowWindow($main, 9)
  [void][LaWin]::SetForegroundWindow($main)
  Start-Sleep -Milliseconds 1000
}
AddLog ("MAIN=" + $script:hwnd + " SIM=" + $sim)

if ($marker -eq "LOGIN_INIT" -or $marker -eq "LOGIN") {
  Start-Sleep -Seconds 3
  ShotWin $shot1
  SendText "root"
  SendKey "`r"
  Start-Sleep -Seconds 5
  SendText "bochs"
  SendKey "`r"
  Start-Sleep -Seconds 6
  ShotWin $shot2
  SendText "uname -a"
  SendKey "`r"
  Start-Sleep -Seconds 1
  SendText "echo la64-gui-ok"
  SendKey "`r"
  Start-Sleep -Seconds 4
  ShotWin $shot3
} elseif ($marker -eq "SHELL") {
  ShotWin $shot2
  SendText "uname -a"
  SendKey "`r"
  Start-Sleep -Seconds 1
  SendText "echo la64-gui-ok"
  SendKey "`r"
  Start-Sleep -Seconds 4
  ShotWin $shot3
}

$txt = ''
if (Test-Path $console) {
  $txt = Read-Logs
  Copy-Item $console $consoleLogin -Force
  AddLog ("EVIDENCE_CONSOLE=" + $consoleLogin)
  $tail = $txt
  if ($tail.Length -gt 2500) { $tail = $tail.Substring($tail.Length - 2500) }
  AddLog ("CONSOLE_TAIL=" + $tail)
}
$loginOk = $txt -match 'bochs-la64 #'
$cmdOk = $txt -match 'la64-gui-ok'
AddLog ("LOGIN_OK=" + $loginOk)
AddLog ("CMD_OK=" + $cmdOk)
AddLog ("RESULT=" + $(if ($loginOk) { "PASS" } else { "FAIL" }))
AddLog ("KEEPING_BOCHS_PID=" + $p.Id)
if ($AutoExit) {
  AddLog ("AUTO_EXIT_PID=" + $p.Id)
  if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
  try { [void]$p.WaitForExit(10000) } catch { }
  exit $(if ($loginOk) { 0 } else { 1 })
}
$p.WaitForExit()
AddLog ("BOCHS_EXITED_CODE=" + $p.ExitCode)
