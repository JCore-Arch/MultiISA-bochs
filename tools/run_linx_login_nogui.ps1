# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path (Join-Path $root 'bochs-3.1'))) { $root = '.' }

$td   = "$root\bochs-3.1\test-debian"
$tests = "$root\tests"
$logs  = "$root\logs"
New-Item -ItemType Directory -Force -Path $tests, $logs | Out-Null
$log  = "$logs\bochsout-linx-login-nogui.txt"
$console = "$logs\bochs-console-virt_linx.log"
$consoleLogin = "$logs\bochs-console-linx-login.log"
$errfile = "$logs\bochs-stderr-virt_linx.log"
$res = "$tests\linx-nogui-result.txt"
$exe  = Join-Path $root 'bochs-3.1\obj-release\bochs.exe'
$cfg  = "$td\bochsrc.linx-linux-login.nogui"
Remove-Item $res -ErrorAction SilentlyContinue
Get-Process bochs -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 500
if (Test-Path $log) { Remove-Item $log -Force }
if (Test-Path $console) { Remove-Item $console -Force }
if (Test-Path $consoleLogin) { Remove-Item $consoleLogin -Force }
if (Test-Path $errfile) { Remove-Item $errfile -Force }
Remove-Item Env:LINX_BOCHS_CTRACE -ErrorAction SilentlyContinue
Remove-Item Env:LINX_BOCHS_CTRACE_START -ErrorAction SilentlyContinue
Remove-Item Env:LINX_BOCHS_CTRACE_MAX -ErrorAction SilentlyContinue
Remove-Item Env:LINX_BOCHS_WARN_TRACE -ErrorAction SilentlyContinue
Remove-Item Env:LINX_BOCHS_TIMER_IRQ -ErrorAction SilentlyContinue
Remove-Item Env:LINX_BOCHS_SYSCALL_TRACE -ErrorAction SilentlyContinue
$env:LINX_BOCHS_UART_CMD = "root`rlinx`rid`recho LOGIN-OK`recho DONE`r"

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

$p = Start-Process -FilePath $exe -ArgumentList '-q','-f',$cfg -PassThru -NoNewWindow -WorkingDirectory $root -RedirectStandardOutput $console -RedirectStandardError $errfile
$deadline = (Get-Date).AddMinutes(4)
$okSeen = $false
while ((Get-Date) -lt $deadline) {
  Start-Sleep -Milliseconds 500
  if (Test-Path $console) {
    $txt = Read-Shared $console
    if ($txt -match 'LOGIN-OK' -and $txt -match 'DONE') { $okSeen = $true; break }
  }
  if ($p.HasExited) { break }
  if (Test-Path $log) { if ((Get-Item $log).Length -gt 400MB) { break } }
}
Start-Sleep -Milliseconds 500
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
$txt = Read-Shared $console
if (Test-Path $console) { Copy-Item $console $consoleLogin -Force }
$loginOk = $txt -match 'LOGIN-OK'
$uidOk = $txt -match 'uid=0'
$cmdOk = $loginOk -and $uidOk
$ok = $okSeen -and $cmdOk
$lines = @(
  ('LOGIN_USER=root'),
  ('PROMPT=[root@linx ~]#'),
  ('LOGIN_OK=' + $loginOk),
  ('UID_OK=' + $uidOk),
  ('CMD_OK=' + $cmdOk),
  ('RESULT=' + $(if ($ok) { 'PASS' } else { 'FAIL' })),
  ('EVIDENCE_STDOUT=' + $console),
  ('EVIDENCE_CONSOLE=' + $consoleLogin),
  ('EVIDENCE_BOCHS_LOG=' + $log),
  ('EVIDENCE_MACHINE_LOG=logs\bochs-console-virt_linx.log')
)
$lines | Out-File -FilePath $res -Encoding UTF8
$lines | Write-Output
Write-Output ("okseen=" + $okSeen + " exited=" + $p.HasExited)
Write-Output ("login_ok=" + $loginOk + " uid0=" + $uidOk)
Write-Output "=== console tail ==="
if ($txt.Length -gt 4000) { Write-Output $txt.Substring($txt.Length - 4000) } else { Write-Output $txt }
if ($ok) { exit 0 } else { exit 1 }
