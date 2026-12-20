# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
param([int]$TimeoutSec = 240)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path (Join-Path $root "bochs-3.1"))) { $root = "." }
$td   = Join-Path $root "bochs-3.1\test-debian"
$exe  = Join-Path $root "bochs-3.1\obj-release\bochs.exe"
$cfg  = Join-Path $td "bochsrc.arm64-login-initrd.nogui"
$tests = Join-Path $root "tests"
$logs  = Join-Path $root "logs"
New-Item -ItemType Directory -Force -Path $tests, $logs | Out-Null
$console = Join-Path $logs "bochs-console-virt_arm.log"
$consoleLogin = Join-Path $logs "bochs-console-arm64-login.log"
$outf = Join-Path $logs "arm64-initrd-stdout.txt"
$errf = Join-Path $logs "arm64-initrd-stderr.txt"
$res  = Join-Path $tests "arm64-initrd-result.txt"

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

if (Test-Path $res) { Remove-Item $res -Force }
if (Test-Path $console) { Remove-Item $console -Force }
if (Test-Path $consoleLogin) { Remove-Item $consoleLogin -Force }
if (Test-Path $outf) { Remove-Item $outf -Force }
if (Test-Path $errf) { Remove-Item $errf -Force }

# Rebuild the initramfs when the login source is newer (intermediates stay
# under tests/arm64-login-build).
$cpio = Join-Path $root "tests\arm64-login-build\arm64-login.cpio"
$src = Join-Path $root "tools\arm64-login\init.c"
if (-not (Test-Path $cpio) -or (Get-Item $src).LastWriteTime -gt (Get-Item $cpio).LastWriteTime) {
  $abs = (Resolve-Path $root).Path
  $wslRoot = "/mnt/" + $abs.Substring(0,1).ToLower() + $abs.Substring(2).Replace('\','/')
  Write-Output "building ARM64 login initramfs..."
  wsl bash -lc "cd '$wslRoot' && bash tools/build_arm64_login_initramfs.sh"
  if ($LASTEXITCODE -ne 0) { throw "ARM64 initramfs build failed" }
}

$p = Start-Process -FilePath $exe -ArgumentList @('-q','-f',$cfg) -PassThru `
     -WorkingDirectory $root -RedirectStandardOutput $outf -RedirectStandardError $errf
$deadline = (Get-Date).AddSeconds($TimeoutSec)
$txt = ''
$ok = $false
while ((Get-Date) -lt $deadline) {
  Start-Sleep -Milliseconds 500
  $txt = (Read-Shared $console) + "`n" + (Read-Shared $outf) + "`n" + (Read-Shared $errf)
  if ($txt -match 'ARM64-LOGIN-OK' -and $txt -match 'uid=0\(root\)' -and
      $txt -match 'root@bochs-arm64') {
    $ok = $true
    break
  }
  if ($p.HasExited) { break }
}
Start-Sleep -Milliseconds 500
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
if (Test-Path $console) { Copy-Item $console $consoleLogin -Force }

$loginOk = ($txt -match 'Welcome to ARM64 Linux')
$uidOk = ($txt -match 'uid=0\(root\)')
$markerOk = ($txt -match 'ARM64-LOGIN-OK')
$lines = @(
  'LOGIN_USER=root',
  'PROMPT=root@bochs-arm64:~#',
  ('LOGIN_OK=' + $loginOk),
  ('UID_OK=' + $uidOk),
  ('CMD_OK=' + $markerOk),
  ('RESULT=' + $(if ($ok) { 'PASS' } else { 'FAIL' })),
  ('EVIDENCE_CONSOLE=' + $consoleLogin),
  ('EVIDENCE_STDOUT=' + $outf),
  ('EVIDENCE_BOCHS_LOG=' + (Join-Path $logs 'bochsout-arm64-login-initrd.txt'))
)
$lines | Out-File -FilePath $res -Encoding UTF8
$lines | Write-Output
$tail = $txt
if ($tail.Length -gt 4000) { $tail = $tail.Substring($tail.Length - 4000) }
Write-Output '=== console tail ==='
Write-Output $tail
if ($ok) { exit 0 } else { exit 1 }
