# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path (Join-Path $root 'bochs-3.1'))) { $root = '.' }

$td   = "$root\bochs-3.1\test-debian"
$tests = "$root\tests"
$logs  = "$root\logs"
New-Item -ItemType Directory -Force -Path $tests, $logs | Out-Null
$log  = "$logs\linx-gui-login-console.txt"
$errfile = "$logs\linx-gui-login-stderr.txt"
$res  = "$tests\linx-gui-result.txt"
$exe  = Join-Path $root 'bochs-3.1\obj-release\bochs.exe'
$cfg  = "$td\bochsrc.linx-linux-login"
if (Test-Path $log) { Remove-Item $log -Force }
if (Test-Path $errfile) { Remove-Item $errfile -Force }
Remove-Item Env:LINX_BOCHS_UART_CMD -ErrorAction SilentlyContinue
Remove-Item Env:LINX_BOCHS_CTRACE -ErrorAction SilentlyContinue
Remove-Item Env:LINX_BOCHS_WARN_TRACE -ErrorAction SilentlyContinue
Remove-Item Env:LINX_BOCHS_TIMER_IRQ -ErrorAction SilentlyContinue
Remove-Item Env:LINX_BOCHS_SYSCALL_TRACE -ErrorAction SilentlyContinue

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public class Win32 {
  public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc cb, IntPtr lParam);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern int GetWindowTextLength(IntPtr hWnd);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr hWnd, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT r);
  [DllImport("user32.dll")] public static extern IntPtr PostMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string title);
  public struct RECT { public int L; public int T; public int R; public int B; }
  public static IntPtr FindWindowForPid(uint pid) {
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

function Shot($path) {
  $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
  $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $g.Dispose(); $bmp.Dispose()
}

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

function TypeKeys($s) {
  [System.Windows.Forms.SendKeys]::SendWait($s)
  Start-Sleep -Milliseconds 400
}

# PC set-1 scan codes for the characters used by the demo commands.
$scan = @{
  'a'=0x1E; 'b'=0x30; 'c'=0x2E; 'd'=0x20; 'e'=0x12; 'f'=0x21; 'g'=0x22;
  'h'=0x23; 'i'=0x17; 'j'=0x24; 'k'=0x25; 'l'=0x26; 'm'=0x32; 'n'=0x31;
  'o'=0x18; 'p'=0x19; 'q'=0x10; 'r'=0x13; 's'=0x1F; 't'=0x14; 'u'=0x16;
  'v'=0x2F; 'w'=0x11; 'x'=0x2D; 'y'=0x15; 'z'=0x2C;
  '0'=0x0B; '1'=0x02; '2'=0x03; '3'=0x04; '4'=0x05; '5'=0x06; '6'=0x07;
  '7'=0x08; '8'=0x09; '9'=0x0A; ' '=0x39; '-'=0x0C
}

function PostKey([uint32]$vk, [uint32]$sc) {
  $down = [IntPtr](($sc -shl 16) -bor 1)
  $up   = [IntPtr](($sc -shl 16) -bor 0xC0000001)
  [Win32]::PostMessage($hwnd, 0x100, [IntPtr]$vk, $down) | Out-Null
  Start-Sleep -Milliseconds 25
  [Win32]::PostMessage($hwnd, 0x101, [IntPtr]$vk, $up) | Out-Null
  Start-Sleep -Milliseconds 25
}

function TypeString([string]$s) {
  foreach ($ch in $s.ToCharArray()) {
    $k = [string]$ch
    if ($scan.ContainsKey($k)) {
      $vk = [int][char]([char]::ToUpper($ch))
      PostKey $vk $scan[$k]
    }
  }
}

function PressEnter() { PostKey 0x0D 0x1C }

$p = Start-Process -FilePath $exe -ArgumentList '-q','-f',$cfg -PassThru -WorkingDirectory $root -RedirectStandardOutput $log -RedirectStandardError $errfile
$deadline = (Get-Date).AddMinutes(4)
$sawLogin = $false
while ((Get-Date) -lt $deadline) {
  Start-Sleep -Milliseconds 500
  if (Test-Path $log) {
    $txt = Read-Shared $log
    if ($txt -match 'login: ') { $sawLogin = $true; break }
  }
  if ($p.HasExited) { break }
}
Start-Sleep -Seconds 1

$hwnd = [IntPtr]::Zero
for ($i = 0; $i -lt 20; $i++) {
  $hwnd = [Win32]::FindWindowForPid([uint32]$p.Id)
  if ($hwnd -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 500
}
$simwnd = [IntPtr]::Zero
if ($hwnd -ne [IntPtr]::Zero) {
  $simwnd = [Win32]::FindWindowEx($hwnd, [IntPtr]::Zero, "SIMWINDOW", $null)
  if ($simwnd -ne [IntPtr]::Zero) { $hwnd = $simwnd }
  [Win32]::ShowWindow($hwnd, 9) | Out-Null
  [Win32]::SetForegroundWindow($hwnd) | Out-Null
  Start-Sleep -Milliseconds 800
}
Shot "$tests\linx-gui-login-1-prompt.png"

$sawShell = $false
if ($sawLogin -and -not $p.HasExited) {
  TypeString "root"; PressEnter
  Start-Sleep -Seconds 1
  TypeString "linx"; PressEnter
  $deadline2 = (Get-Date).AddSeconds(25)
  while ((Get-Date) -lt $deadline2) {
    Start-Sleep -Milliseconds 500
    $txt = Read-Shared $log
    if ($txt -match '\[root@linx') { $sawShell = $true; break }
  }
  if (-not $sawShell) {
    # Fallback: SendKeys via the foreground window.
    [System.Windows.Forms.SendKeys]::SendWait("root{ENTER}")
    Start-Sleep -Seconds 1
    [System.Windows.Forms.SendKeys]::SendWait("linx{ENTER}")
    $deadline2 = (Get-Date).AddSeconds(15)
    while ((Get-Date) -lt $deadline2) {
      Start-Sleep -Milliseconds 500
      $txt = Read-Shared $log
      if ($txt -match '\[root@linx') { $sawShell = $true; break }
    }
  }
  Start-Sleep -Milliseconds 600
  Shot "$tests\linx-gui-login-2-shell.png"
  TypeString "id"; PressEnter
  Start-Sleep -Milliseconds 800
  TypeString "echo gui ok"; PressEnter
  Start-Sleep -Milliseconds 1000
  Shot "$tests\linx-gui-login-3-id.png"
  Start-Sleep -Milliseconds 500
  Shot "$tests\linx-gui-login-4-final.png"
}
Start-Sleep -Milliseconds 500
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
$txt = if (Test-Path $log) { Read-Shared $log } else { "" }
Write-Output ("window=" + $hwnd + " loginprompt=" + $sawLogin + " shell=" + $sawShell + " uid0=" + ($txt -match 'uid=0') + " guiok=" + ($txt -match 'gui ok'))
$loginOk = $txt -match '\[root@linx'
$uidOk = $txt -match 'uid=0'
$guiOk = $txt -match 'gui ok'
$cmdOk = $uidOk -and $guiOk
$lines = @(
  ('LOGIN_USER=root'),
  ('PROMPT=[root@linx ~]#'),
  ('LOGIN_OK=' + $loginOk),
  ('UID_OK=' + $uidOk),
  ('GUI_OK=' + $guiOk),
  ('CMD_OK=' + $cmdOk),
  ('RESULT=' + $(if ($loginOk -and $cmdOk) { 'PASS' } else { 'FAIL' })),
  ('EVIDENCE_STDOUT=' + $log),
  ('EVIDENCE_CONSOLE=logs\bochs-console-virt_linx.log'),
  ('SCREENSHOTS=tests\linx-gui-login-*.png')
)
$lines | Out-File -FilePath $res -Encoding UTF8
$lines | Write-Output
Write-Output "=== console tail ==="
if ($txt.Length -gt 3000) { Write-Output $txt.Substring($txt.Length - 3000) } else { Write-Output $txt }
if ($loginOk -and $cmdOk) { exit 0 } else { exit 1 }
