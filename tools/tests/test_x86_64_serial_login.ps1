# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
param(
  [string]$Cfg = 'bochs-3.1\test-debian\bochsrc.amd64-serial',
  [string]$Exe = '',
  [int]$TimeoutSec = 600,
  [string]$User = 'root',
  [string]$Password = 'bochs'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (-not (Test-Path (Join-Path $root 'bochs-3.1'))) { $root = '.' }
if ([string]::IsNullOrEmpty($Exe)) {
  $Exe = Join-Path $root 'bochs-3.1\obj-release\bochs.exe'
}
if (-not [System.IO.Path]::IsPathRooted($Cfg)) { $Cfg = Join-Path $root $Cfg }

$tests = Join-Path $root 'tests'
$logs = Join-Path $root 'logs'
New-Item -ItemType Directory -Force -Path $tests, $logs | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$outf = Join-Path $tests 'test-x86-64-serial.out'
$errf = Join-Path $tests 'test-x86-64-serial.err'
$resultFile = Join-Path $tests 'test-x86-64-serial-result.txt'
$transcript = Join-Path $logs ('x86-64-serial-' + $stamp + '.log')
Remove-Item $outf, $errf, $resultFile -ErrorAction SilentlyContinue

if (-not (Test-Path $Cfg)) { throw "missing config: $Cfg" }
if (-not (Test-Path $Exe)) { throw "missing bochs: $Exe" }
$disk = Join-Path $root 'boot.fs\amd64-boot\debian-13-nocloud-amd64-test.raw'
if (-not (Test-Path $disk)) { throw "missing disk image: $disk (place the provisioned Debian 13 test image under boot.fs\amd64-boot)" }
# Bochs leaves <image>.lock behind when a previous emulator is killed.
$lock = $disk + '.lock'
if ((Test-Path $lock) -and -not (Get-Process bochs -ErrorAction SilentlyContinue)) {
  Remove-Item -LiteralPath $lock -Force
  Write-Output ("removed stale lock: " + $lock)
}
$cfgText = Get-Content -Path $Cfg -Raw
if ($cfgText -notmatch 'mode=socket-server,\s*dev=[^:\r\n]+:(\d+)') {
  throw "cannot find socket port in $Cfg"
}
$port = [int]$Matches[1]

$p = Start-Process -FilePath $Exe -ArgumentList @('-q','-f',$Cfg) -PassThru -WorkingDirectory $root -RedirectStandardOutput $outf -RedirectStandardError $errf
$client = New-Object System.Net.Sockets.TcpClient
$connected = $false
$deadline = (Get-Date).AddSeconds(20)
while ((Get-Date) -lt $deadline) {
  try {
    $client.Connect('127.0.0.1', $port)
    $connected = $true
    break
  } catch {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { break }
  }
}

$loginReady = $false
$shellReady = $false
$rootOk = $false
$idOk = $false
$archOk = $false
$autoLogin = $false
$script:sb = New-Object System.Text.StringBuilder

if ($connected) {
  $script:stream = $client.GetStream()
  $script:stream.ReadTimeout = 1000

  function Read-Available([int]$WaitMs = 300) {
    $buf = New-Object byte[] 8192
    $until = (Get-Date).AddMilliseconds($WaitMs)
    while ((Get-Date) -lt $until) {
      try {
        if (-not $script:stream.DataAvailable) {
          Start-Sleep -Milliseconds 50
          continue
        }
        $n = $script:stream.Read($buf, 0, $buf.Length)
        if ($n -gt 0) {
          [void]$script:sb.Append([System.Text.Encoding]::ASCII.GetString($buf, 0, $n))
        }
      } catch {
        break
      }
    }
  }

  function Wait-ForText([string]$Pattern, [int]$TimeoutSec) {
    $until = (Get-Date).AddSeconds($TimeoutSec)
    while ((Get-Date) -lt $until) {
      Read-Available 300
      if ($script:sb.ToString() -match $Pattern) { return $true }
      if ($script:p.HasExited) { return $false }
    }
    return $false
  }

  function Send-Line([string]$Text) {
    $bytes = [System.Text.Encoding]::ASCII.GetBytes($Text + "`r")
    $script:stream.Write($bytes, 0, $bytes.Length)
    $script:stream.Flush()
  }

  $ready = Wait-ForText 'root@bochs|login:\s*$' $TimeoutSec
  if ($ready -and ($script:sb.ToString() -match 'root@bochs')) {
    # The provisioned image auto-logs in root on ttyS0.
    $autoLogin = $true
    $loginReady = $true
    $shellReady = $true
  } elseif ($ready) {
    $loginReady = $true
    Send-Line $User
    if (Wait-ForText 'Password:' 30) {
      Send-Line $Password
      if (Wait-ForText 'root@bochs' 40) {
        $shellReady = $true
      }
    }
  }
  if ($shellReady) {
    Send-Line 'echo SERIAL_LOGIN_$((6*7))'
    $rootOk = Wait-ForText 'SERIAL_LOGIN_42' 30
    Send-Line 'id'
    $idOk = Wait-ForText 'uid=0\(root\)' 30
    Send-Line 'echo ARCH_$(uname -m)'
    $archOk = Wait-ForText 'ARCH_x86_64' 30
  }
}

$ok = $loginReady -and $shellReady -and $rootOk -and $idOk -and $archOk
$text = ''
if ($script:sb -ne $null) { $text = $script:sb.ToString() }
$text | Out-File -FilePath $transcript -Encoding UTF8

$lines = @(
  ('CONFIG=' + $Cfg),
  ('EXE=' + $Exe),
  ('SOCKET_CONNECTED=' + $connected),
  ('AUTO_LOGIN=' + $autoLogin),
  ('SERIAL_LOGIN=' + $loginReady),
  ('ROOT_SHELL=' + $shellReady),
  ('ROOT_UID=' + $idOk),
  ('ARCH_X86_64=' + $archOk),
  ('RESULT=' + $(if ($ok) { 'PASS' } else { 'FAIL' })),
  ('TRANSCRIPT=' + $transcript)
)
$lines | Out-File -FilePath $resultFile -Encoding UTF8
$lines | Write-Output

if (-not $ok) {
  Write-Output '=== serial tail ==='
  if ($text.Length -gt 2000) { $text.Substring($text.Length - 2000) } else { $text }
  if (Test-Path $errf) {
    Write-Output '=== stderr tail ==='
    Get-Content $errf -Tail 20
  }
}

try { $client.Close() } catch { }
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
try { [void]$p.WaitForExit(10000) } catch { }
if ($ok) { exit 0 } else { exit 1 }
