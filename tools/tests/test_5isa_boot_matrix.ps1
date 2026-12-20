# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
#Requires -Version 5.1
<#
  Five-ISA boot matrix driver.

  Reads tools\tests\matrix_targets.txt (isa|script|result|params), runs each
  target in its own in-process PowerShell runspace, and summarizes the verdicts.

  Logs : <repo>\logs
  Temp : <repo>\tests
#>
param(
    [switch]$SkipExisting,
    [string[]]$Only = @(),
    [int]$Retries = 1
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $repo
$logs = Join-Path $repo 'logs'
$tests = Join-Path $repo 'tests'
New-Item -ItemType Directory -Force -Path $logs, $tests | Out-Null
$targetsFile = Join-Path $PSScriptRoot 'matrix_targets.txt'

function Get-Verdict {
    param([string]$Path)
    if (-not (Test-Path $Path)) { return 'MISSING' }
    $txt = Get-Content $Path -Raw -ErrorAction SilentlyContinue
    if ($txt -match 'RESULT=PASS') { return 'PASS' }
    return 'FAIL'
}

function Invoke-Target {
    param([string]$Path, [hashtable]$Parameters)
    Write-Host ("  runspace: {0}" -f $Path)
    $runner = [powershell]::Create()
    [void]$runner.AddCommand($Path)
    foreach ($key in $Parameters.Keys) {
        $value = $Parameters[$key]
        if ($value -is [bool]) {
            if ($value) { [void]$runner.AddParameter($key) }
        } else {
            [void]$runner.AddParameter($key, $value)
        }
    }
    $output = @()
    try {
        $output = $runner.Invoke()
    } catch {
        Write-Host ('  invoke error: ' + $_.Exception.Message)
    }
    foreach ($line in $output) { Write-Host ([string]$line) }
    if ($runner.HadErrors) {
        foreach ($err in $runner.Streams.Error) {
            Write-Host ('  stderr: ' + $err.ToString())
        }
    }
    $runner.Dispose()
}

$summary = New-Object System.Collections.Generic.List[string]
$summary.Add(("Five-ISA matrix {0:yyyy-MM-dd HH:mm:ss}" -f (Get-Date)))
$allPass = $true

foreach ($line in Get-Content $targetsFile) {
    $line = $line.Trim()
    if ($line -eq '' -or $line.StartsWith('#')) { continue }
    $parts = $line.Split('|')
    $isa = $parts[0].Trim()
    if ($Only.Count -gt 0 -and $Only -notcontains $isa) { continue }
    $scriptRel = $parts[1].Trim()
    $resultRel = $parts[2].Trim()
    $params = @{}
    if ($parts.Length -ge 4 -and $parts[3].Trim() -ne '') {
        foreach ($token in $parts[3].Trim().Split(';')) {
            $kv = $token.Split('=', 2)
            if ($kv.Length -eq 1) {
                $params[$kv[0]] = $true
            } else {
                $params[$kv[0]] = $kv[1]
            }
        }
    }

    $resultPath = Join-Path $repo $resultRel
    $verdict = Get-Verdict $resultPath
    if ($SkipExisting -and $verdict -eq 'PASS') {
        Write-Host ("[{0}] existing PASS, skipped ({1})" -f $isa, $resultRel)
        $summary.Add(("{0,-12} PASS  result={1}  (skipped)" -f $isa, $resultRel))
        continue
    }

    $attempt = 0
    do {
        Write-Host ("[{0}] running {1}" -f $isa, $scriptRel)
        if (Test-Path $resultPath) { Remove-Item $resultPath -Force }
        Invoke-Target -Path (Join-Path $repo $scriptRel) -Parameters $params
        $verdict = Get-Verdict $resultPath
        $attempt++
        if ($verdict -ne 'PASS' -and $attempt -le $Retries) {
            Write-Host ("[{0}] {1}; retry {2}/{3}" -f $isa, $verdict, $attempt, $Retries)
        }
    } while ($verdict -ne 'PASS' -and $attempt -le $Retries)
    if ($verdict -ne 'PASS') { $allPass = $false }
    Write-Host ("[{0}] {1}" -f $isa, $verdict)
    $note = if ($attempt -gt 1) { "  attempts=$attempt" } else { "" }
    $summary.Add(("{0,-12} {1}  result={2}{3}" -f $isa, $verdict, $resultRel, $note))
}

if ($allPass) { $summary.Add('RESULT=PASS') } else { $summary.Add('RESULT=FAIL') }
$summary.Add("LOGS_DIR=$logs")
$summary.Add("INTERMEDIATE_DIR=$tests")

$out = Join-Path $tests 'linux-login-summary.txt'
$summary | Set-Content -Encoding ASCII $out
Write-Host ($summary -join [Environment]::NewLine)
if (-not $allPass) { exit 1 }
exit 0
