# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
#Requires -Version 5.1
<#
  Full project validation: core regression + five-ISA boot matrix.

  Outputs
    logs\full-validation-<stamp>.log        transcript of this run
    tests\full-validation-report.txt        consolidated report
    tests\test_all-summary.txt              core summary (written by test_all.ps1)
    tests\linux-login-summary.txt           matrix summary (written by the driver)

  Both child scripts run in in-process runspaces, so their `exit` calls stay
  isolated and no powershell.exe children are created.
#>
param(
    [switch]$SkipBootMatrix,
    [switch]$SkipExistingLogins
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $repo
$logs = Join-Path $repo 'logs'
$tests = Join-Path $repo 'tests'
New-Item -ItemType Directory -Force -Path $logs, $tests | Out-Null

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$logPath = Join-Path $logs ('full-validation-' + $stamp + '.log')
$reportPath = Join-Path $tests 'full-validation-report.txt'
$script:haveTranscript = $false
try {
    Start-Transcript -Path $logPath -Force | Out-Null
    $script:haveTranscript = $true
} catch {
    Write-Host ('WARN: transcript unavailable: ' + $_.Exception.Message)
}

function Invoke-ScriptFile {
    param([string]$Path, [hashtable]$Parameters)
    Write-Host ('  runspace: ' + $Path)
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
    try {
        $output = $runner.Invoke()
        foreach ($line in $output) { Write-Host ([string]$line) }
    } catch {
        Write-Host ('  invoke error: ' + $_.Exception.Message)
    }
    if ($runner.HadErrors) {
        foreach ($err in $runner.Streams.Error) {
            Write-Host ('  stderr: ' + $err.ToString())
        }
    }
    $runner.Dispose()
}

$report = New-Object System.Collections.Generic.List[string]
$report.Add(("Full validation {0:yyyy-MM-dd HH:mm:ss}" -f (Get-Date)))
$allPass = $true

# --- core regression ----------------------------------------------------
$coreSummary = Join-Path $tests 'test_all-summary.txt'
if (Test-Path $coreSummary) { Remove-Item $coreSummary -Force }
Write-Host '=== core regression (test_all.ps1) ==='
Invoke-ScriptFile -Path (Join-Path $repo 'test_all.ps1') -Parameters @{}
$coreText = if (Test-Path $coreSummary) { (Get-Content $coreSummary -Tail 1) } else { '' }
$coreOk = $coreText -match '(\d+) passed, 0 failed'
if (-not $coreOk) { $allPass = $false }
$report.Add(("CORE    {0}  {1}" -f $(if ($coreOk) { 'PASS' } else { 'FAIL' }), $coreText))

# --- five-ISA boot matrix ----------------------------------------------
if (-not $SkipBootMatrix) {
    $matrixSummary = Join-Path $tests 'linux-login-summary.txt'
    if (Test-Path $matrixSummary) { Remove-Item $matrixSummary -Force }
    Write-Host '=== five-ISA boot matrix ==='
    $matrixParams = @{}
    if ($SkipExistingLogins) { $matrixParams['SkipExisting'] = $true }
    Invoke-ScriptFile -Path (Join-Path $repo 'tools\tests\test_5isa_boot_matrix.ps1') `
        -Parameters $matrixParams
    $bootOk = (Test-Path $matrixSummary) -and
              ((Get-Content $matrixSummary -Raw) -match 'RESULT=PASS')
    if (-not $bootOk) { $allPass = $false }
    if (Test-Path $matrixSummary) {
        foreach ($line in Get-Content $matrixSummary) {
            if ($line -match '^\S+\s+(PASS|FAIL)') { $report.Add('BOOT    ' + $line) }
        }
    }
    $report.Add(("BOOT    {0}  summary={1}" -f $(if ($bootOk) { 'PASS' } else { 'FAIL' }), $matrixSummary))
}

$report.Add(("RESULT={0}" -f $(if ($allPass) { 'PASS' } else { 'FAIL' })))
$report.Add("LOG=$logPath")
$report.Add("REPORT=$reportPath")
$report | Set-Content -Encoding UTF8 $reportPath
Write-Host ($report -join [Environment]::NewLine)

if ($script:haveTranscript) {
    try { Stop-Transcript | Out-Null } catch { }
}
if (-not $allPass) { exit 1 }
exit 0
