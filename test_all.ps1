# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
param(
  [switch]$IncludeLinuxBoots,
  [int]$LoongBootTimeoutSec = 120,
  [int]$LinxBootTimeoutSec = 180
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (-not (Test-Path (Join-Path $root 'bochs-3.1'))) {
  $root = Split-Path -Parent $PSScriptRoot
}
$exe  = Join-Path $root 'bochs-3.1\obj-release\bochs.exe'
$td   = Join-Path $root 'bochs-3.1\test-debian'
$testsDir = Join-Path $root 'tests'
$logsDir  = Join-Path $root 'logs'
function New-SymtestElf([string]$dest) {
  $addrLo = [Convert]::ToUInt32('80010000', 16)
  $addrHi = [Convert]::ToUInt32('ffffffff', 16)
  $text = New-Object byte[] 16
  $strtab = [System.Text.Encoding]::ASCII.GetBytes("`0start_kernel`0")
  $shstrtab = [System.Text.Encoding]::ASCII.GetBytes("`0.text`0.symtab`0.strtab`0.shstrtab`0")
  $syms = New-Object System.IO.MemoryStream
  $sw = New-Object System.IO.BinaryWriter($syms)
  $sw.Write((New-Object byte[] 24))
  $sw.Write([uint32]1)
  $sw.Write([byte]0x12)
  $sw.Write([byte]0)
  $sw.Write([uint16]1)
  $sw.Write($addrLo)
  $sw.Write($addrHi)
  $sw.Write([uint64]16)
  $sw.Flush()
  [byte[]]$symtab = $syms.ToArray()
  $ms = New-Object System.IO.MemoryStream
  $w = New-Object System.IO.BinaryWriter($ms)
  $w.Write([byte[]]@(0x7f, 0x45, 0x4c, 0x46, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0))
  $w.Write([uint16]2)
  $w.Write([uint16]233)
  $w.Write([uint32]1)
  $w.Write($addrLo)
  $w.Write($addrHi)
  $w.Write([uint64]64)
  $w.Write([uint64]288)
  $w.Write([uint32]0)
  $w.Write([uint16]64)
  $w.Write([uint16]56)
  $w.Write([uint16]2)
  $w.Write([uint16]64)
  $w.Write([uint16]5)
  $w.Write([uint16]4)
  $w.Write((New-Object byte[] 56))
  $w.Write([uint32]1)
  $w.Write([uint32]5)
  $w.Write([uint64]176)
  $w.Write($addrLo)
  $w.Write($addrHi)
  $w.Write($addrLo)
  $w.Write($addrHi)
  $w.Write([uint64]16)
  $w.Write([uint64]16)
  $w.Write([uint64]8)
  $w.Write($text)
  $w.Write($symtab)
  $w.Write($strtab)
  $w.Write($shstrtab)
  $pad = 288 - [int]$ms.Position
  if ($pad -gt 0) { $w.Write((New-Object byte[] $pad)) }
  $w.Write((New-Object byte[] 64))
  $writeShdr = {
    param([uint32]$name, [uint32]$type, [uint64]$flags, [uint32]$addrLo, [uint32]$addrHi,
          [uint64]$off, [uint64]$size, [uint32]$link, [uint32]$info, [uint64]$align, [uint64]$entsize)
    $w.Write($name)
    $w.Write($type)
    $w.Write($flags)
    $w.Write($addrLo)
    $w.Write($addrHi)
    $w.Write($off)
    $w.Write($size)
    $w.Write($link)
    $w.Write($info)
    $w.Write($align)
    $w.Write($entsize)
  }
  & $writeShdr 1 1 6 $addrLo $addrHi 176 16 0 0 16 0
  & $writeShdr 7 2 0 0 0 192 48 3 1 8 24
  & $writeShdr 15 3 0 0 0 240 14 0 0 1 0
  & $writeShdr 23 3 0 0 0 254 33 0 0 1 0
  $w.Flush()
  [System.IO.File]::WriteAllBytes($dest, $ms.ToArray())
  $w.Close()
}

New-Item -ItemType Directory -Force -Path $testsDir, $logsDir | Out-Null
New-SymtestElf (Join-Path $testsDir 'symtest-linx64.elf')
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$script:haveTranscript = $false
try {
  Start-Transcript -Path (Join-Path $logsDir ('test_all-' + $stamp + '.log')) -Force | Out-Null
  $script:haveTranscript = $true
} catch {
  Write-Host ('WARN: transcript unavailable: ' + $_.Exception.Message)
}
$script:pass = 0
$script:fail = 0

function Check([string]$name, [bool]$ok, [string]$detail = '') {
  if ($ok) {
    $script:pass++
    Write-Host ('[PASS] ' + $name)
  } else {
    $script:fail++
    if ($detail -ne '') {
      Write-Host ('[FAIL] ' + $name + ' -- ' + $detail)
    } else {
      Write-Host ('[FAIL] ' + $name)
    }
  }
}

function Archive-Log([string]$path, [string]$destDir) {
  if (-not (Test-Path $path)) { return }
  try {
    New-Item -ItemType Directory -Force -Path $destDir | Out-Null
    Move-Item -LiteralPath $path -Destination $destDir -Force
  } catch {
    Write-Host ('WARN: could not archive ' + $path + ': ' + $_.Exception.Message)
  }
}

function Test-Text([string]$name, [string]$text, [string]$pattern, [bool]$regex = $false) {
  if ($regex) {
    Check $name ($text -match $pattern) $pattern
  } else {
    Check $name $text.Contains($pattern) $pattern
  }
}

function Read-TextShared([string]$path) {
  if (-not (Test-Path $path)) { return '' }
  try {
    $fs = [System.IO.File]::Open($path, 'Open', 'Read', 'ReadWrite')
    $sr = New-Object System.IO.StreamReader($fs)
    $t = $sr.ReadToEnd()
    $sr.Close()
    $fs.Close()
    return $t
  } catch {
    return ''
  }
}

function Run-Bochs([string]$cfg, [string]$tag, $cmds, [bool]$dbg, [int]$timeoutMs) {
  $argv = @('-q', '-f', $cfg)
  if ($dbg) { $argv += '-dbg' }
  $out = Join-Path $testsDir ('test-' + $tag + '.out')
  $err = Join-Path $testsDir ('test-' + $tag + '.err')
  Remove-Item $out, $err -ErrorAction SilentlyContinue
  $cmdFile = $null
  if ($dbg) {
    $cmdFile = Join-Path $testsDir ('test-' + $tag + '.cmds.txt')
    Set-Content -Path $cmdFile -Value $cmds -Encoding ASCII
  }

  $argLine = ($argv | ForEach-Object {
    if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ }
  }) -join ' '
  $psi = New-Object System.Diagnostics.ProcessStartInfo
  $psi.FileName = $exe
  $psi.Arguments = $argLine
  $psi.WorkingDirectory = $root
  $psi.UseShellExecute = $false
  $psi.CreateNoWindow = $true
  $psi.RedirectStandardOutput = $true
  $psi.RedirectStandardError = $true
  $psi.RedirectStandardInput = $dbg

  $p = [System.Diagnostics.Process]::Start($psi)
  $outTask = $p.StandardOutput.ReadToEndAsync()
  $errTask = $p.StandardError.ReadToEndAsync()
  if ($dbg) {
    try {
      [byte[]]$cmdBytes = [System.Text.Encoding]::ASCII.GetBytes(($cmds -join "`n") + "`n")
      $p.StandardInput.BaseStream.Write($cmdBytes, 0, $cmdBytes.Length)
      $p.StandardInput.BaseStream.Flush()
      $p.StandardInput.BaseStream.Close()
    } catch { }
  }
  if (-not $p.WaitForExit($timeoutMs)) {
    try { $p.Kill() } catch { }
    $p.WaitForExit()
  }
  $text = $outTask.Result + "`n" + $errTask.Result
  if ($outTask.Result -ne '') { Set-Content -Path $out -Value $outTask.Result -Encoding UTF8 }
  if ($errTask.Result -ne '') { Set-Content -Path $err -Value $errTask.Result -Encoding UTF8 }
  return $text
}

function Test-Self([string]$name, [string]$cfg, [string]$machine, [string]$marker,
                   [string]$extraMarker = '') {
  $log = Join-Path $logsDir ('bochs-console-' + $machine + '.log')
  Remove-Item $log -ErrorAction SilentlyContinue
  $out = Run-Bochs $cfg ($name + '-self') @('c', 'q') $true 30000
  $con = Read-TextShared $log
  $halt = $out -match 'ISA stopped \(halted\)'
  $msg = $con.Contains($marker)
  $extra = ($extraMarker -eq '') -or $con.Contains($extraMarker)
  Check ('self-test/' + $name) ($halt -and $msg -and $extra) `
    ('halt=' + $halt + ' marker=' + $msg + ' extra=' + $extra)
}

function Test-MarkerRun([string]$name, [string]$cfg, [string]$marker, [int]$timeoutMs = 20000) {
  $out = Run-Bochs $cfg ('machine-' + $name) $null $false $timeoutMs
  Check ('machine/' + $name) $out.Contains($marker) $marker
}

function Wait-ConsoleMarker([string]$machine, [string]$marker, [int]$timeoutSec) {
  $log = Join-Path $logsDir ('bochs-console-' + $machine + '.log')
  $deadline = (Get-Date).AddSeconds($timeoutSec)
  while ((Get-Date) -lt $deadline) {
    $t = Read-TextShared $log
    if ($t.Contains($marker)) { return $true }
    Start-Sleep -Milliseconds 500
  }
  return $false
}

function Test-LinuxBoot([string]$name, [string]$cfg, [string]$machine, [string]$marker,
                        [int]$timeoutSec, [hashtable]$env = @{}) {
  $log = Join-Path $logsDir ('bochs-console-' + $machine + '.log')
  Remove-Item $log -ErrorAction SilentlyContinue
  $saved = @{}
  foreach ($k in $env.Keys) {
    $saved[$k] = [Environment]::GetEnvironmentVariable($k)
    [Environment]::SetEnvironmentVariable($k, $env[$k])
  }
  $out = Join-Path $testsDir ('test-boot-' + $name + '.out')
  $err = Join-Path $testsDir ('test-boot-' + $name + '.err')
  Remove-Item $out, $err -ErrorAction SilentlyContinue
  $p = Start-Process -FilePath $exe -ArgumentList @('-q', '-f', $cfg) -PassThru `
       -WorkingDirectory $root -RedirectStandardOutput $out -RedirectStandardError $err
  $ok = Wait-ConsoleMarker $machine $marker $timeoutSec
  if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
  foreach ($k in $saved.Keys) {
    [Environment]::SetEnvironmentVariable($k, $saved[$k])
  }
  Check ('linux-boot/' + $name) $ok $marker
}

Write-Host '=== Bochs 5-ISA full test ==='
Check 'build/bochs.exe exists' (Test-Path $exe) $exe

# --- built-in self-tests -------------------------------------------------
Test-Self 'riscv64' (Join-Path $td 'bochsrc.riscv') 'virt_riscv' `
  'Bochs RISC-V64 Sv39 MMU self-test OK'
Test-Self 'loongarch64' (Join-Path $td 'bochsrc.la64') 'virt_loong' `
  'Bochs LoongArch64 self-test OK (LA64 subset)'
Test-Self 'arm64' (Join-Path $td 'bochsrc.arm64') 'virt_arm' `
  'Bochs ARM64 virt machine self-test OK' 'LSE=Y'
Test-Self 'linxisa' (Join-Path $td 'bochsrc.linx.nogui') 'virt_linx' `
  'Bochs LinxISA self-test OK (LX32)'

# --- RISC-V machine feature payloads ------------------------------------
Test-MarkerRun 'opensbi-payload' (Join-Path $td 'bochsrc.opensbi-payload') 'PAYLOAD OK'
Test-MarkerRun 'opensbi-timer' (Join-Path $td 'bochsrc.opensbi-timer') 'SBI TIMER OK'
Test-MarkerRun 'opensbi-plic' (Join-Path $td 'bochsrc.opensbi-plic') 'PLIC IRQ OK'

# --- LinxISA debugger features ------------------------------------------
$linx = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx' @(
  'r', 'set $a0 = 0x12345678', 'r', 'set $a0 = 0', 'fpu',
  'x /8xb 0x0', 'xp /8xb 0x0',
  'setpmem 0x2000 4 0x11223344', 'x /4xb 0x2000',
  'page 0x0', 'tlb 0x0', 'info cpu', 'info tab', 'info idt',
  'info tlb', 'info device', 'crc 0x0 0x10', 'u', 'info pipeline',
  'setpmem 0x10000000 1 0x41', 'info device mmio', 'info device uart',
  'info device irq', 'q') $true 30000
Test-Text 'linx/registers' $linx 'ISA: linxisa'
Test-Text 'linx/set-reg' $linx 'a0\s+=\s+0x00000000_12345678' $true
Test-Text 'linx/fpu' $linx 'FPU/SIMD state is not available for ISA linxisa'
Test-Text 'linx/mem-read' $linx '0x0000000000000000'
Test-Text 'linx/mem-write-readback' $linx '0x44\s+0x33\s+0x22\s+0x11' $true
Test-Text 'linx/page-walk' $linx 'LinxISA translation'
Test-Text 'linx/tlb' $linx 'LinxISA TLB lookup'
Test-Text 'linx/tlb-all' $linx 'LinxISA TLB: 8192 entries'
Test-Text 'linx/sysregs' $linx 'LinxISA system registers'
Test-Text 'linx/sreg-official' $linx 'ELPR0\.\.3' $true
Test-Text 'linx/sreg-cstate' $linx 'CSTATE:\s+ACR' $true
Test-Text 'linx/sreg-trapno' $linx 'TRAPNO:'
Test-Text 'linx/sreg-mmu' $linx '(?s)MMTBASE:.*MMCONFIG:' $true
Test-Text 'linx/info-tab' $linx 'Active translation for pc'
Test-Text 'linx/vector-table' $linx 'LinxISA trap vector'
Test-Text 'linx/device-map' $linx 'machine: virt_linx'
Test-Text 'linx/crc' $linx '0x[0-9a-f]{8}' $true
Test-Text 'linx/disasm' $linx 'addi a3, zero, 0x3'
Test-Text 'linx/pipeline' $linx 'Pipeline: isa=linxisa'
Test-Text 'linx/dev-mmio' $linx 'WR 0x000010000000'
Test-Text 'linx/dev-uart' $linx 'UART16550:'
Test-Text 'linx/irq-trace' $linx 'IRQ trace:'

$linxstep = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-step' @(
  's', 's', 'q') $true 30000
Test-Text 'linx/step-decode' $linxstep 'decoded:'
Test-Text 'linx/step-pc' $linxstep 'ISA stepped 1'

$linxw = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-watch' @(
  'watch write 0x2000 4', 'c', 'watch', 'unwatch 0x2000', 'watch', 'c', 'q') $true 30000
Test-Text 'linx/watch-hit' $linxw 'Caught write watch point'
Test-Text 'linx/watch-hits' $linxw 'wr 0x0*2000 len=4 hits=1' $true
Test-Text 'linx/watch-list' $linxw 'No watchpoints'
Test-Text 'linx/watch-halt' $linxw 'ISA stopped (halted)'

$linxp = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-pbreak' @(
  'pbreak 0x10', 'blist', 'c', 'blist', 'q') $true 30000
Test-Text 'linx/pbreak-list' $linxp 'pbreakpoint'
Test-Text 'linx/pbreak-hit' $linxp 'ISA stopped \(breakpoint\) at pc=0x00000000_00000010' $true
Test-Text 'linx/pbreak-hits' $linxp 'pbreakpoint.*0x0*10 hits=1' $true

$linxv = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-vwatch' @(
  'vwatch write 0x2000 4', 'vwatch', 'c', 'vwatch',
  'vunwatch 0x2000', 'vwatch', 'c', 'q') $true 30000
Test-Text 'linx/vwatch-write' $linxv 'Caught write virtual watch point'
Test-Text 'linx/vwatch-hits' $linxv 'wr VA 0x00000000_00002000 len=4 hits=1'
Test-Text 'linx/vwatch-list' $linxv 'No virtual watchpoints'
Test-Text 'linx/vwatch-halt' $linxv 'ISA stopped (halted)'

$linxg = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-guards' @(
  'sreg', 'info flags', 'info gdt', 'trace on', 'take nmi', 'p', 'where', 'q') $true 30000
Test-Text 'linx/x86-guards' $linxg 'only available for the x86 backend'

# Native (non-x86) debugger commands on LinxISA
$linxdbg = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-native' @(
  'sreg', 'info flags', 'bt', 'print-stack 2',
  'trace on', 's 2', 'trace off',
  'set $CSTATE = 0x1234', 'sreg', 'set $CSTATE = 0', 'q') $true 60000
Test-Text 'linx/sreg-native' $linxdbg 'LinxISA system registers'
Test-Text 'linx/flags-native' $linxdbg 'SETC condition='
Test-Text 'linx/bt' $linxdbg 'Backtrace \(linxisa' $true
Test-Text 'linx/print-stack' $linxdbg 'STACK 0x' 
Test-Text 'linx/trace' $linxdbg 'ISA instruction tracing enabled'
Test-Text 'linx/trace-insn' $linxdbg '0x00000000_00000000:' 
Test-Text 'linx/set-sysreg' $linxdbg 'CSTATE = 0x00000000_00001234'

$linxtr = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-trace-regmem' @(
  'trace on', 'trace-reg on', 'trace-mem on', 's 6',
  'trace-mem off', 'trace-reg off', 'trace off', 'q') $true 60000
Test-Text 'linx/trace-reg' $linxtr '  regs:'
Test-Text 'linx/trace-mem' $linxtr 'mem: W addr=0x00000000_00002000 size=1'

$linxtr2 = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-trace-sysreg' @(
  'set $a0 = 0xAA', 'setpmem 0x4010 4 0x0011103B',
  'set $tpc = 0x4010', 'trace on', 'trace-reg on', 's', 'q') $true 60000
Test-Text 'linx/trace-sysreg' $linxtr2 'sysreg: W GP=0x00000000_000000aa'

$linxsw = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-sysregwatch' @(
  'set $sysregwatch = 0x1', 'set $sysregwatchmode = 5', 'set $a0 = 0xAA',
  'setpmem 0x4020 4 0x0011103B', 'set $tpc = 0x4020',
  'c', 'sreg', 'q') $true 60000
Test-Text 'linx/sysreg-watch' $linxsw 'ISA stopped \(sysreg watch\)' $true
Test-Text 'linx/sysreg-watch-view' $linxsw 'ssrwatch:  GP\(0x1\)' $true

$linxrw = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-sysregwatch-read' @(
  'set $sysregwatch = 0x1', 'set $sysregwatchmode = 2',
  'setpmem 0x4040 4 0x0010013B', 'set $tpc = 0x4040',
  'c', 'sreg', 'q') $true 60000
Test-Text 'linx/sysreg-watch-read' $linxrw 'ISA stopped \(sysreg watch\)' $true
Test-Text 'linx/sysreg-watch-read-view' $linxrw 'ssrwatch:  GP\(0x1\) R' $true

# SSR microscope: named SSR operands, last guest SSR access and vector labels.
$linxssr = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-ssr' @(
  'set $a0 = 0x1234',
  'setpmem 0x4000 4 0x0011103B',
  'setpmem 0x4004 4 0x0010013B',
  'u 0x4000 0x4008',
  'set $tpc = 0x4000', 's', 'sreg',
  'set $tpc = 0x4004', 's', 'sreg',
  'info linux', 'info ivt', 'q') $true 60000
Test-Text 'linx/disasm-ssrset-name' $linxssr 'ssrset 0x1 \(GP\), a0' $true
Test-Text 'linx/disasm-ssrget-name' $linxssr 'ssrget a0, 0x1 \(GP\)' $true
Test-Text 'linx/last-ssr-write' $linxssr 'last SSR:  W GP\(0x1\)=0x00000000_00001234' $true
Test-Text 'linx/last-ssr-read' $linxssr 'last SSR:  R GP\(0x1\)=0x00000000_00001234' $true
Test-Text 'linx/info-linux-lasttrap' $linxssr 'last trap: none'
Test-Text 'linx/ivt-vector-syscall' $linxssr 'trap=16\(syscall' $true
Test-Text 'linx/ivt-vector-interrupt' $linxssr 'trap=44\(interrupt' $true

$linxev = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-eventstop' @(
  'set $syscallstop = 1', 'c', 'info linux', 'q') $true 60000
Test-Text 'linx/eventstop-syscall' $linxev 'ISA stopped \(syscall\)' $true
Test-Text 'linx/eventstop-syscall-info' $linxev 'last syscall nr=64 \(write\)' $true

$linxtrstop = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-trapstop' @(
  'set $trapstop = 1', 'set $trapfilter = 17', 'c', 'info ivt', 'sreg', 'q') $true 60000
Test-Text 'linx/eventstop-trap' $linxtrstop 'ISA stopped \(trap\)' $true
Test-Text 'linx/eventstop-trap-info' $linxtrstop 'trapnum=17\(breakpoint\)' $true
Test-Text 'linx/trap-filter' $linxtrstop 'trapfilter: trapnum=17 \(breakpoint\)' $true

$linxtf2 = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-trapfilter-miss' @(
  'set $trapstop = 1', 'set $trapfilter = 16', 'c', 'q') $true 60000
Test-Text 'linx/trap-filter-miss' $linxtf2 'ISA stopped (halted)'

# ELF symbol loading (LinxISA Linux vmlinux)
$linxsym = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-elf' @(
  'ldsym "tests/symtest-linx64.elf"',
  'slist "start_kernel"', 'lb "start_kernel"', 'blist',
  'set $tpc = "start_kernel"', 'r', 'info pipeline', 'where',
  'page "start_kernel"', 'tlb "start_kernel"', 'q') $true 120000
Test-Text 'linx/elf-symbols' $linxsym 'Loaded \d+ symbols from ELF' $true
Test-Text 'linx/elf-symbol-lookup' $linxsym 'start_kernel'
Test-Text 'linx/elf-symbol-breakpoint' $linxsym 'lbreakpoint.*0xffffffff' $true
Test-Text 'linx/pc-symbol' $linxsym 'pc\s+= 0xffffffff[0-9a-f_]+ \(start_kernel' $true
Test-Text 'linx/pipeline-symbol' $linxsym 'pc=0xffffffff[0-9a-f_]+ \(start_kernel' $true
Test-Text 'linx/where-symbol' $linxsym '#0 0xffffffff[0-9a-f_]+ \(start_kernel' $true
Test-Text 'linx/page-symbol' $linxsym 'Walk VA 0xffffffff[0-9a-f_]+ \(start_kernel' $true
Test-Text 'linx/tlb-symbol' $linxsym 'Lookup VA 0xffffffff[0-9a-f_]+ \(start_kernel' $true

# Step over, ACRC syscall state and trap history
$linxso = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-step-over' @(
  'p', 'q') $true 30000
Test-Text 'linx/step-over' $linxso 'ISA stepped 1'

$linxdone = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-done' @(
  'c', 'info linux', 'info ivt', 'q') $true 30000
Test-Text 'linx/info-linux' $linxdone 'LinxISA Linux ABI'
Test-Text 'linx/info-linux-ptregs' $linxdone 'pt_regs: tpc='
Test-Text 'linx/info-linux-syscall' $linxdone 'last syscall nr=64 \(write\)' $true
Test-Text 'linx/trap-history' $linxdone 'trapnum=17\(breakpoint\)' $true
Test-Text 'linx/trap-decoded' $linxdone 'cause=0x0 argv=1' $true

$linxcall = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-step-call' @(
  'setpmem 0x4000 4 0x00044001', 'setpmem 0x4004 4 0x00000001',
  'set $pc = 0x4000', 'p', 'q') $true 30000
Test-Text 'linx/step-over-call' $linxcall 'ISA stepped over' 

$linxc = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-cond' @(
  'lb 0x10 if "$pc == 0x10"', 'c',
  'lb 0x30 if "$pc == 0x99"', 'c', 'blist', 'q') $true 30000
Test-Text 'linx/cond-true' $linxc 'condition set'
Test-Text 'linx/cond-stop' $linxc 'ISA stopped \(breakpoint\) at pc=0x00000000_00000010' $true
Test-Text 'linx/cond-skip' $linxc 'ISA stopped (halted)'
Test-Text 'linx/cond-list' $linxc '$pc == 0x99'
Test-Text 'linx/cond-hits-true' $linxc '0x0*10 hits=1' $true
Test-Text 'linx/cond-hits-false' $linxc '0x0*30 hits=0' $true

$linxpc = Run-Bochs (Join-Path $td 'bochsrc.linx.nogui') 'dbg-linx-pcond' @(
  'pbreak 0x10 if "$pc == 0x10"', 'c', 'q') $true 30000
Test-Text 'linx/pcond-stop' $linxpc 'ISA stopped \(breakpoint\) at pc=0x00000000_00000010' $true

# --- RISC-V debugger features (Sv39 walk) -------------------------------
$rv = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv' @(
  'r', 'set $t0 = 0x12345678', 'r', 'set $t0 = 0', 'fpu',
  'u', 'info pipeline', 'info flags', 'bt', 'print-stack 2', 'x /8xb 0x80000000',
  'setpmem 0x83f00000 4 0x11223344', 'x /4xb 0x83f00000',
  'c', 'page 0x30000000', 'tlb 0x30000000', 'info cpu', 'info tab',
  'info tlb', 'info idt', 'info device', 'crc 0x80000000 0x80000010',
  'info device plic', 'info device clint', 'info device rtc',
  'info device virtio', 'setpmem 0x00100000 1 1', 'info device irq',
  'info device mmio', 'info device uart',
  'set $mstatus = 0x1800', '? $mstatus',
  'set $satp = 0x8000000000080000', '? $satp', 'q') $true 30000
Test-Text 'riscv/self-test-output' $rv 'A-OK'
Test-Text 'riscv/registers-alias' $rv 'x2/sp'
Test-Text 'riscv/set-alias' $rv 'x5/t0\s+=\s+0x00000000_12345678' $true
Test-Text 'riscv/info-flags' $rv 'mstatus: MIE='
Test-Text 'riscv/sysreg-set' $rv 'mstatus = 0x00000000_00001800'
Test-Text 'riscv/satp-set' $rv 'satp = 0x80000000_00080000'
Test-Text 'riscv/bt' $rv 'Backtrace \(riscv64' $true
Test-Text 'riscv/print-stack' $rv 'Stack address size 8'
Test-Text 'riscv/fpu' $rv 'RISC-V FP registers'
Test-Text 'riscv/disasm' $rv 'addi ra, zero, 1'
Test-Text 'riscv/pipeline' $rv 'Pipeline: isa=riscv64'
Test-Text 'riscv/mem-write-readback' $rv '0x44\s+0x33\s+0x22\s+0x11' $true
Test-Text 'riscv/sv39-leaf' $rv 'leaf L0'
Test-Text 'riscv/sv39-pa' $rv 'pa=0x00000000_10000000'
Test-Text 'riscv/tlb' $rv 'RISC-V TLB lookup'
Test-Text 'riscv/tlb-all' $rv 'RISC-V TLB: 256 entries'
Test-Text 'riscv/tlb-entry' $rv 'va=0x00000000_30000000'
Test-Text 'riscv/sysregs' $rv 'satp'
Test-Text 'riscv/info-tab' $rv 'Active translation for pc'
Test-Text 'riscv/vector-table' $rv 'RISC-V trap vectors'
Test-Text 'riscv/device-map' $rv 'machine: virt_riscv'
Test-Text 'riscv/crc' $rv '0x[0-9a-f]{8}' $true
Test-Text 'riscv/plic-dump' $rv 'PLIC: base=0x0c000000'
Test-Text 'riscv/clint-dump' $rv 'CLINT: base=0x02000000'
Test-Text 'riscv/rtc-dump' $rv 'goldfish RTC:'
Test-Text 'riscv/virtio-dump' $rv 'virtio-mmio blk: base=0x10002000'
Test-Text 'riscv/irq-trace' $rv 'IRQ trace:'
Test-Text 'riscv/irq-record' $rv 'plic\s+line=1' $true
Test-Text 'riscv/dev-mmio' $rv 'WR 0x000010000000'
Test-Text 'riscv/dev-uart' $rv 'UART16550:'

$rvv = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-vwatch' @(
  'vwatch read 0x80000000 4', 'vwatch', 'c', 'vwatch',
  'vunwatch 0x80000000', 'c', 'q') $true 30000
Test-Text 'riscv/vwatch-read' $rvv 'Caught read virtual watch point'
Test-Text 'riscv/vwatch-hits' $rvv 'rd VA 0x00000000_80000000 len=4 hits=1'
Test-Text 'riscv/vwatch-halt' $rvv 'A-OK'

$rvtr = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-trace' @(
  'trace on', 'trace-reg on', 'trace-mem on', 's 30',
  'trace-mem off', 'trace-reg off', 'trace off', 'q') $true 60000
Test-Text 'riscv/trace-reg' $rvtr '  regs:'
Test-Text 'riscv/trace-mem' $rvtr 'mem: W addr=0x00000000_10000000 size=1'

$rvtr2 = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-trace-sysreg' @(
  'set $x5 = 0x77', 'setpmem 0x80010010 4 0x34029073',
  'set $pc = 0x80010010', 'trace on', 'trace-reg on', 's', 'q') $true 60000
Test-Text 'riscv/trace-sysreg' $rvtr2 'sysreg: W mscratch=0x00000000_00000077'

$rvsw = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-sysregwatch' @(
  'set $sysregwatch = 0x340', 'set $sysregwatchmode = 5', 'set $x5 = 0x77',
  'setpmem 0x80010020 4 0x34029073', 'set $pc = 0x80010020',
  'c', 'sreg', 'q') $true 60000
Test-Text 'riscv/sysreg-watch' $rvsw 'ISA stopped \(sysreg watch\)' $true
Test-Text 'riscv/sysreg-watch-view' $rvsw 'csrwatch:  mscratch\(0x340\)' $true

$rvchg = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-sysregwatch-unchanged' @(
  'set $sysregwatch = 0x340', 'set $sysregwatchmode = 5', 'set $x5 = 0',
  'setpmem 0x80010050 4 0x34029073', 'set $pc = 0x80010050',
  'c', 'q') $true 60000
Test-Text 'riscv/sysreg-watch-unchanged' $rvchg 'ISA stopped (halted)'

$rvrw = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-sysregwatch-read' @(
  'set $sysregwatch = 0x300', 'set $sysregwatchmode = 2',
  'setpmem 0x80010030 4 0x30002073', 'set $pc = 0x80010030',
  'c', 'sreg', 'q') $true 60000
Test-Text 'riscv/sysreg-watch-read' $rvrw 'ISA stopped \(sysreg watch\)' $true
Test-Text 'riscv/sysreg-watch-read-view' $rvrw 'csrwatch:  mstatus\(0x300\) R' $true

$rvrw2 = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-sysregwatch-wronly' @(
  'set $sysregwatch = 0x300', 'set $sysregwatchmode = 1',
  'setpmem 0x80010030 4 0x30002073', 'set $pc = 0x80010030',
  'c', 'q') $true 60000
Test-Text 'riscv/sysreg-watch-wronly' $rvrw2 'ISA stopped (halted)'

$rvlinux = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-linux' @(
  'info linux', 'q') $true 30000
Test-Text 'riscv/info-linux' $rvlinux 'RISC-V Linux ABI'
Test-Text 'riscv/info-linux-ptregs' $rvlinux 'pt_regs:'

$rvivt = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-ivt' @(
  'set $mtvec = 0x80000000', 'info ivt', 'q') $true 30000
Test-Text 'riscv/ivt-disasm' $rvivt 'cause\s+0 .*addi' $true

$rvtrap = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-trapstop' @(
  'set $trapstop = 1', 'set $trapfilter = 1', 'set $pc = 0xdeadbeef', 'c',
  'info linux', 'info ivt', 'sreg', 'q') $true 60000
Test-Text 'riscv/eventstop-trap' $rvtrap 'ISA stopped \(trap\)' $true
Test-Text 'riscv/eventstop-trap-cause' $rvtrap 'cause=0x00000000_00000001' $true
Test-Text 'riscv/trap-filter' $rvtrap 'trapfilter: cause=1'
Test-Text 'riscv/trap-history' $rvtrap 'Recent traps \(1 total' $true
Test-Text 'riscv/trap-history-cause' $rvtrap 'insn-access'

$rvtf2 = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-trapfilter-miss' @(
  'set $trapstop = 1', 'set $trapfilter = 2',
  'set $pc = 0xdeadbeef', 'c', 'info linux', 'q') $true 60000
Test-Text 'riscv/trap-filter-miss' $rvtf2 'ISA stopped (halted)'
Test-Text 'riscv/trap-filter-miss-cause' $rvtf2 'cause=0x00000000_00000001' $true

# CSR microscope + FP named registers.
$rvext = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-ext' @(
  'set $x5 = 0x1234',
  'setpmem 0x80010000 4 0x30002073',
  'set $pc = 0x80010000', 's', 'sreg',
  'setpmem 0x80010004 4 0x34029073',
  'set $pc = 0x80010004', 's', 'sreg',
  'set $f0 = 0x1122334455667788', 'fpu', 'q') $true 60000
Test-Text 'riscv/last-csr-read' $rvext 'last CSR:  R mstatus\(0x300\)=0x00000000_00000000' $true
Test-Text 'riscv/last-csr-write' $rvext 'last CSR:  W mscratch\(0x340\)=0x00000000_00001234' $true
Test-Text 'riscv/fpreg-f0' $rvext 'f0  = 0x11223344_55667788'

$rvsys = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-syscallstop' @(
  'setpmem 0x80010000 4 0x00000073', 'set $pc = 0x80010000',
  'set $x17 = 64', 'set $syscallstop = 1', 'c', 'info linux', 'q') $true 60000
Test-Text 'riscv/eventstop-syscall' $rvsys 'ISA stopped \(syscall\)' $true
Test-Text 'riscv/eventstop-syscall-info' $rvsys 'last ECALL: nr=64'

# Debugger-printed addresses use '_' separators; the lexer must accept them.
$rvu = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-underscore' @(
  'x /4xb 0x8000_0000', 'page 0x8000_0000', 'q') $true 30000
Test-Text 'riscv/underscore-addr' $rvu '0x93\s+0x00\s+0x10\s+0x00' $true
Test-Text 'riscv/underscore-page' $rvu 'paging off: identity pa=0x00000000_80000000'

$rvc = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-cond' @(
  'lb 0x80000010 if "$pc == 0x80000010"', 'c',
  'lb 0x80000020 if "$x2 == 0xdead"', 'c', 'blist', 'q') $true 30000
Test-Text 'riscv/cond-stop' $rvc 'ISA stopped \(breakpoint\) at pc=0x00000000_80000010' $true
Test-Text 'riscv/cond-skip' $rvc 'A-OK'
Test-Text 'riscv/cond-hits-true' $rvc '0x0*80000010 hits=1' $true
Test-Text 'riscv/cond-hits-false' $rvc '0x0*80000020 hits=0' $true

# Physical breakpoint hit counters on ARM64 / LoongArch (same generic path).
$armbp = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-pbreak' @(
  'pbreak 0x40000000', 'c', 'blist', 'q') $true 30000
Test-Text 'arm64/pbreak-hits' $armbp 'pbreakpoint.*0x0*40000000 hits=1' $true

$labp = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-pbreak' @(
  'pbreak 0x80000000', 'c', 'blist', 'q') $true 30000
Test-Text 'la64/pbreak-hits' $labp 'pbreakpoint.*0x0*80000000 hits=1' $true

$rva = Run-Bochs (Join-Path $td 'bochsrc.riscv') 'dbg-riscv-cond-alias' @(
  'lb 0x400042a0 if "$x2 == 0x7f"', 'c', 'q') $true 30000
Test-Text 'riscv/cond-alias' $rva 'ISA stopped \(breakpoint\) at pc=0x00000000_400042a0' $true

# --- LoongArch64 debugger features --------------------------------------
$la = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64' @(
  'r', 'set $t0 = 0x12345678', 'r', 'set $t0 = 0', 'fpu',
  'u', 'info pipeline', 'x /8xb 0x80000000',
  'setpmem 0x83f00000 4 0x11223344', 'x /4xb 0x83f00000',
  'page 0x80000000', 'tlb 0x80000000', 'info cpu', 'info tab',
  'info tlb', 'info idt', 'info device', 'crc 0x80000000 0x80000010',
  'setpmem 0x1fe001e0 1 0x41',
  'info device mmio', 'info device uart', 'q') $true 30000
Test-Text 'la64/registers' $la 'ISA: loongarch64'
Test-Text 'la64/set-alias' $la 'r12/t0\s+=\s+0x00000000_12345678' $true
Test-Text 'la64/fpu' $la 'LoongArch FPU registers'
Test-Text 'la64/disasm' $la 'lu12i_w r1'
Test-Text 'la64/pipeline' $la 'Pipeline: isa=loongarch64'
Test-Text 'la64/mem-write-readback' $la '0x44\s+0x33\s+0x22\s+0x11' $true
Test-Text 'la64/page-walk' $la 'LoongArch translation'
Test-Text 'la64/tlb' $la 'LoongArch TLB lookup'
Test-Text 'la64/tlb-all' $la 'LoongArch TLB: 64 entries'
Test-Text 'la64/sysregs' $la 'LoongArch system registers'
Test-Text 'la64/info-tab' $la 'Active translation for pc'
Test-Text 'la64/vector-table' $la 'LoongArch exception vectors'
Test-Text 'la64/device-map' $la 'machine: virt_loong'
Test-Text 'la64/crc' $la '0x[0-9a-f]{8}' $true
Test-Text 'la64/dev-mmio' $la 'WR 0x00001fe001e0'
Test-Text 'la64/dev-uart' $la 'UART16550:'

$lav = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-vwatch' @(
  'vwatch read 0x80000000 4', 'vwatch', 'c', 'vwatch',
  'vunwatch 0x80000000', 'c', 'q') $true 30000
Test-Text 'la64/vwatch-read' $lav 'Caught read virtual watch point'
Test-Text 'la64/vwatch-hits' $lav 'rd VA 0x00000000_80000000 len=4 hits=1'
Test-Text 'la64/vwatch-halt' $lav 'ISA stopped (halted)'

$ladbg = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-native' @(
  'sreg', 'info flags', 'bt', 'print-stack 2',
  'set $crmd = 0x8', '? $crmd', 'set $eentry = 0x80000000', '? $eentry',
  'set $dmw0 = 0x8000000000000001', '? $dmw0',
  'trace on', 's 2', 'trace off', 'q') $true 60000
Test-Text 'la64/info-flags' $ladbg 'crmd: PLV='
Test-Text 'la64/sreg-decoded' $ladbg 'CRMD: PLV='
Test-Text 'la64/sreg-dmw' $ladbg 'DMW0: VSEG='
Test-Text 'la64/bt' $ladbg 'Backtrace \(loongarch64' $true
Test-Text 'la64/print-stack' $ladbg 'Stack address size 8'
Test-Text 'la64/csr-set' $ladbg 'crmd = 0x00000000_00000008'
Test-Text 'la64/eentry-set' $ladbg 'eentry = 0x00000000_80000000'
Test-Text 'la64/dmw-set' $ladbg 'dmw0 = 0x80000000_00000001'
Test-Text 'la64/trace-insn' $ladbg '0x00000000_80000000: lu12i_w'

$latr = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-trace' @(
  'trace on', 'trace-reg on', 'trace-mem on', 's 10',
  'trace-mem off', 'trace-reg off', 'trace off', 'q') $true 60000
Test-Text 'la64/trace-reg' $latr '  regs:'
Test-Text 'la64/trace-mem' $latr 'mem: W addr=0x00000000_1fe001e0 size=1'

$latr2 = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-trace-sysreg' @(
  'set $t0 = 0x99', 'setpmem 0x80010010 4 0x04000C2C',
  'set $pc = 0x80010010', 'trace on', 'trace-reg on', 's', 'q') $true 60000
Test-Text 'la64/trace-sysreg' $latr2 'sysreg: W misc=0x00000000_00000099'

$lasw = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-sysregwatch' @(
  'set $sysregwatch = 0x3', 'set $sysregwatchmode = 5', 'set $t0 = 0x99',
  'setpmem 0x80010020 4 0x04000C2C', 'set $pc = 0x80010020',
  'c', 'sreg', 'q') $true 60000
Test-Text 'la64/sysreg-watch' $lasw 'ISA stopped \(sysreg watch\)' $true
Test-Text 'la64/sysreg-watch-view' $lasw 'csrwatch:  misc\(0x3\)' $true

$larw = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-sysregwatch-read' @(
  'set $sysregwatch = 0x3', 'set $sysregwatchmode = 2',
  'setpmem 0x80010030 4 0x04000C00', 'set $pc = 0x80010030',
  'c', 'sreg', 'q') $true 60000
Test-Text 'la64/sysreg-watch-read' $larw 'ISA stopped \(sysreg watch\)' $true
Test-Text 'la64/sysreg-watch-read-view' $larw 'csrwatch:  misc\(0x3\) R' $true

$lalinux = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-linux' @(
  'info linux', 'q') $true 30000
Test-Text 'la64/info-linux' $lalinux 'LoongArch Linux ABI'
Test-Text 'la64/info-linux-ptregs' $lalinux 'pt_regs:'
Test-Text 'la64/info-linux-nosyscall' $lalinux 'no syscall recorded yet'

$laivt = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-ivt' @(
  'set $eentry = 0x80000000', 'info ivt', 'q') $true 30000
Test-Text 'la64/ivt-disasm' $laivt 'INT\s+@0x00000000_80000000:.*lu12i_w r1' $true
Test-Text 'la64/ivt-names' $laivt 'SYS'

$lasys = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-syscallstop' @(
  'set $syscallstop = 1', 'c', 'info linux', 'q') $true 60000
Test-Text 'la64/eventstop-syscall' $lasys 'ISA stopped \(syscall\)' $true
Test-Text 'la64/eventstop-syscall-info' $lasys 'last syscall: nr=0'

$latrap = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-trapstop' @(
  'set $trapstop = 1', 'set $trapfilter = 8', 'set $crmd = 0x18',
  'set $pc = 0x0000deadbeef000000', 'c', 'info linux', 'info ivt', 'sreg', 'q') $true 60000
Test-Text 'la64/eventstop-trap' $latrap 'ISA stopped \(trap\)' $true
Test-Text 'la64/eventstop-trap-code' $latrap 'code=8 \(ADE\)' $true
Test-Text 'la64/trap-filter' $latrap 'trapfilter: Ecode=8 \(ADE\)' $true
Test-Text 'la64/trap-history' $latrap 'Recent exceptions \(1 total' $true
Test-Text 'la64/trap-history-code' $latrap 'code=8 \(ADE\)' $true

$latf2 = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-trapfilter-miss' @(
  'set $trapstop = 1', 'set $trapfilter = 11', 'lb 0x1000',
  'set $crmd = 0x18', 'set $pc = 0x0000deadbeef000000',
  'c', 'info linux', 'q') $true 60000
Test-Text 'la64/trap-filter-miss' $latf2 'ISA stopped \(breakpoint\) at pc=0x00000000_00001000' $true
Test-Text 'la64/trap-filter-miss-exc' $latf2 'code=8 \(ADE\)' $true

# CSR microscope + FP/LSX named registers.
$laext = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-ext' @(
  'set $t0 = 0x1234',
  'setpmem 0x80010000 4 0x04000C00',
  'set $pc = 0x80010000', 's', 'sreg',
  'setpmem 0x80010004 4 0x04000C2C',
  'set $pc = 0x80010004', 's', 'sreg',
  'set $f0 = 0x1122334455667788', 'set $v0 = 0xdeadbeef', 'fpu', 'q') $true 60000
Test-Text 'la64/last-csr-read' $laext 'last CSR:  R misc\(0x3\)=0x00000000_00000000' $true
Test-Text 'la64/last-csr-write' $laext 'last CSR:  W misc\(0x3\)=0x00000000_00001234' $true
Test-Text 'la64/fpreg-f0' $laext 'f0  = 0x11223344_55667788'
Test-Text 'la64/fpreg-v0' $laext 'v0  = 0x00000000_00000000_00000000_deadbeef'

$lairq = Run-Bochs (Join-Path $td 'bochsrc.la64') 'dbg-la64-irqstop' @(
  'set $crmd = 0xc', 'set $ecfg = 0x800', 'set $tcfg = 1',
  'set $irqstop = 1', 'c', 'q') $true 60000
Test-Text 'la64/eventstop-irq' $lairq 'ISA stopped \(interrupt\)' $true

# --- ARM64 debugger features --------------------------------------------
$arm = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64' @(
  'r', 'set $x9 = 0x12345678', 'r', 'set $x9 = 0', 'fpu',
  'u', 'info pipeline', 'info flags', 'bt', 'print-stack 2', 'x /8xb 0x40000000',
  'setpmem 0x43f00000 4 0x11223344', 'x /4xb 0x43f00000',
  'page 0x40000000', 'tlb 0x40000000', 'info cpu', 'info tab',
  'info tlb', 'info idt', 'info device', 'crc 0x40000000 0x40000010',
  'info device gic', 'info device pl011', 'info device virtio', 'info device irq',
  'setpmem 0x09000000 1 0x41',
  'info device mmio', 'info device uart',
  'set $ttbr0_el1 = 0x12345000', '? $ttbr0_el1', 'q') $true 30000
Test-Text 'arm64/registers' $arm 'ISA: arm64'
Test-Text 'arm64/registers-alias' $arm 'x29/fp'
Test-Text 'arm64/registers-lr' $arm 'x30/lr'
Test-Text 'arm64/pstate-reg' $arm 'pstate/flags'
Test-Text 'arm64/set-reg' $arm 'x9\s+=\s+0x00000000_12345678' $true
Test-Text 'arm64/info-flags' $arm 'pstate: N=' 
Test-Text 'arm64/bt' $arm 'Backtrace \(arm64' $true
Test-Text 'arm64/print-stack' $arm 'Stack address size 8'
Test-Text 'arm64/sysreg-set' $arm 'ttbr0_el1 = 0x00000000_12345000'
Test-Text 'arm64/sysreg-get' $arm '0x00000000_12345000'
Test-Text 'arm64/fpu' $arm 'ARM64 FP/SIMD registers'
Test-Text 'arm64/disasm' $arm 'movz x1, #0x900, lsl #16'
Test-Text 'arm64/pipeline' $arm 'Pipeline: isa=arm64'
Test-Text 'arm64/mem-write-readback' $arm '0x44\s+0x33\s+0x22\s+0x11' $true
Test-Text 'arm64/page-walk' $arm 'ARM64 translation'
Test-Text 'arm64/tlb' $arm 'ARM64 TLB lookup'
Test-Text 'arm64/tlb-all' $arm 'ARM64 TLB: 512 slots'
Test-Text 'arm64/sysregs' $arm 'ARM64 system registers'
Test-Text 'arm64/sreg-midr' $arm 'MIDR=0x411fd070'
Test-Text 'arm64/info-tab' $arm 'Active translation for pc'
Test-Text 'arm64/vector-table' $arm 'ARM64 exception vectors'
Test-Text 'arm64/device-map' $arm 'machine: virt_arm'
Test-Text 'arm64/crc' $arm '0x[0-9a-f]{8}' $true
Test-Text 'arm64/gic-dump' $arm 'GICv2:'
Test-Text 'arm64/pl011-dump' $arm 'PL011: base=0x09000000'
Test-Text 'arm64/virtio-dump' $arm 'virtio-mmio blk: base=0x0a000000'

$armstep = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-step' @(
  's', 's', 'q') $true 30000
Test-Text 'arm64/step-decode' $armstep 'decoded:'
Test-Text 'arm64/step-pc' $armstep 'ISA stepped 1'
Test-Text 'arm64/irq-trace' $arm 'IRQ trace:'
Test-Text 'arm64/dev-mmio' $arm 'WR 0x000009000000'
Test-Text 'arm64/dev-uart' $arm 'UART16550:'

# ARM64 microscope extras: system-instruction disassembly, FP/SIMD named
# registers and additional system-register views.
$armext = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-ext' @(
  'setpmem 0x43f00000 4 0xD53BD040',
  'setpmem 0x43f00004 4 0xD5182001',
  'setpmem 0x43f00008 4 0xAA0203E0',
  'setpmem 0x43f0000c 4 0x8B020020',
  'setpmem 0x43f00010 4 0xD37CEC20',
  'setpmem 0x43f00014 4 0xF9400420',
  'setpmem 0x43f00018 4 0xF8627820',
  'setpmem 0x43f0001c 4 0xF8410420',
  'setpmem 0x43f00020 4 0xD5033F9F',
  'setpmem 0x43f00024 4 0xD69F03E0',
  'setpmem 0x43f00028 4 0xD503207F',
  'setpmem 0x43f0002c 4 0xD4200000',
  'u 0x43f00000 0x43f00030',
  'setpmem 0x43f00040 4 0xD51BD040',
  'set $x0 = 0x1234', 'set $pc = 0x43f00040', 's',
  'set $d0 = 0x1122334455667788', 'set $s1 = 0xdeadbeef',
  'set $q2 = 0x12345678', 'fpu',
  'set $fpcr = 0x1', 'set $fpsr = 0x2',
  'set $amair_el1 = 0x11223344', '? $amair_el1', 'sreg', 'q') $true 60000
Test-Text 'arm64/disasm-mrs' $armext 'mrs x0, tpidr_el0'
Test-Text 'arm64/disasm-msr' $armext 'msr ttbr0_el1, x1'
Test-Text 'arm64/disasm-mov' $armext 'mov x0, x2'
Test-Text 'arm64/disasm-add-reg' $armext 'add x0, x1, x2'
Test-Text 'arm64/disasm-lsl' $armext 'lsl x0, x1, #4'
Test-Text 'arm64/disasm-ldr-reg' $armext 'ldr x0, \[x1, x2, lsl #3\]' $true
Test-Text 'arm64/disasm-ldr-post' $armext 'ldr x0, \[x1\], #16' $true
Test-Text 'arm64/disasm-dsb' $armext 'dsb sy'
Test-Text 'arm64/disasm-eret' $armext 'eret'
Test-Text 'arm64/disasm-wfi' $armext 'wfi'
Test-Text 'arm64/disasm-brk' $armext 'brk #0x0'
Test-Text 'arm64/fpreg-d0' $armext 'v0  = 0x00000000_00000000_11223344_55667788'
Test-Text 'arm64/fpreg-s1' $armext 'v1  = 0x00000000_00000000_00000000_deadbeef'
Test-Text 'arm64/fpreg-q2' $armext 'v2  = 0x00000000_00000000_00000000_12345678'
Test-Text 'arm64/sreg-fpcr' $armext 'fpcr=0x00000001 fpsr=0x00000002'
Test-Text 'arm64/sreg-amair' $armext 'amair_el1= 0x00000000_11223344'
Test-Text 'arm64/last-sysreg' $armext 'last sysreg: W tpidr_el0=0x00000000_00001234'

# LSE atomics: execution is covered by the self-test "LSE=Y" marker; these
# checks cover disassembly of the same instructions in the built-in firmware.
$armlse = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-lse' @(
  'u 0x40000148', 'u 0x40000154', 'u 0x40000160', 'q') $true 30000
Test-Text 'arm64/disasm-ldadd' $armlse 'ldadd x5, x7, \[x0\]' $true
Test-Text 'arm64/disasm-swp' $armlse 'swp x8, x9, \[x0\]' $true
Test-Text 'arm64/disasm-cas' $armlse 'cas x10, x11, \[x0\]' $true

$armv = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-vwatch' @(
  'vwatch read 0x40000000 4', 'vwatch', 'c', 'vwatch',
  'vunwatch 0x40000000', 'c', 'q') $true 30000
Test-Text 'arm64/vwatch-read' $armv 'Caught read virtual watch point'
Test-Text 'arm64/vwatch-hits' $armv 'rd VA 0x00000000_40000000 len=4 hits=1'
Test-Text 'arm64/vwatch-halt' $armv 'ISA stopped (halted)'

$armtr = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-trace' @(
  'trace on', 'trace-reg on', 'trace-mem on', 's 30',
  'trace-mem off', 'trace-reg off', 'trace off', 'q') $true 60000
Test-Text 'arm64/trace-reg' $armtr '  regs:'
Test-Text 'arm64/trace-mem' $armtr 'mem: W addr=0x00000000_09000000 size=1'

$armtr2 = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-trace-sysreg' @(
  'setpmem 0x43f00050 4 0xD51BD040', 'set $x0 = 0x55',
  'set $pc = 0x43f00050', 'trace on', 'trace-reg on', 's', 'q') $true 60000
Test-Text 'arm64/trace-sysreg' $armtr2 'sysreg: W tpidr_el0=0x00000000_00000055'

$armsw = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-sysregwatch' @(
  'set $sysregwatch = 0xDE82', 'set $sysregwatchmode = 5',
  'setpmem 0x43f00060 4 0xD51BD040', 'set $x0 = 0x55',
  'set $pc = 0x43f00060', 'c', 'sreg', 'q') $true 60000
Test-Text 'arm64/sysreg-watch' $armsw 'ISA stopped \(sysreg watch\)' $true
Test-Text 'arm64/sysreg-watch-view' $armsw 'sysregwatch: tpidr_el0 \(0xde82\)' $true

$armrw = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-sysregwatch-read' @(
  'set $sysregwatch = 0xDE82', 'set $sysregwatchmode = 2',
  'setpmem 0x43f00070 4 0xD53BD040', 'set $pc = 0x43f00070',
  'c', 'sreg', 'q') $true 60000
Test-Text 'arm64/sysreg-watch-read' $armrw 'ISA stopped \(sysreg watch\)' $true
Test-Text 'arm64/sysreg-watch-read-view' $armrw 'sysregwatch: tpidr_el0 \(0xde82\) R' $true

$armlinux = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-linux' @(
  'info linux', 'q') $true 30000
Test-Text 'arm64/info-linux' $armlinux 'ARM64 Linux ABI'
Test-Text 'arm64/info-linux-ptregs' $armlinux 'pt_regs:'

$armtrap = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-trapstop' @(
  'set $trapstop = 1', 'set $trapfilter = 0x21', 'set $pc = 0xdeadbeef',
  'c', 'info linux', 'info ivt', 'sreg', 'q') $true 60000
Test-Text 'arm64/eventstop-trap' $armtrap 'ISA stopped \(trap\)' $true
Test-Text 'arm64/eventstop-trap-ec' $armtrap 'EC=0x21' $true
Test-Text 'arm64/trap-filter' $armtrap 'trapfilter: EC=0x21'
Test-Text 'arm64/exc-history' $armtrap 'Recent exceptions'
Test-Text 'arm64/exc-history-ec' $armtrap 'sync from_el=1 EC=0x21' $true
Test-Text 'arm64/exc-history-elr' $armtrap 'ELR=0x00000000_deadbeef'

$armtf2 = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-trapfilter-miss' @(
  'set $trapstop = 1', 'set $trapfilter = 0x3C', 'lb 0x200',
  'set $pc = 0xdeadbeef', 'c', 'info linux', 'q') $true 60000
Test-Text 'arm64/trap-filter-miss' $armtf2 'ISA stopped \(breakpoint\) at pc=0x00000000_00000200' $true
Test-Text 'arm64/trap-filter-miss-exc' $armtf2 'EC=0x21' $true

# ARM64 frame records are {saved x29, saved x30} at [fp], [fp+8].
$armbt = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-bt' @(
  'setpmem 0x43f00208 4 0x43f00008',
  'set $x29 = 0x43f00200', 'set $x30 = 0x43f00004',
  'set $sp = 0x43f00100', 'set $pc = 0x43f00000',
  'bt 4', 'q') $true 30000
Test-Text 'arm64/bt-frame-ra' $armbt '#1 0x00000000_43f00004 .*\[ra\]' $true
Test-Text 'arm64/bt-frame-fp' $armbt '#2 0x00000000_43f00008 .*\[fp\]' $true

$armsvc = Run-Bochs (Join-Path $td 'bochsrc.arm64') 'dbg-arm64-syscallstop' @(
  'set $vbar_el1 = 0x40000000', 'setpmem 0x40010000 4 0xD4000001',
  'set $pc = 0x40010000', 'set $x8 = 64', 'set $syscallstop = 1',
  'c', 'info linux', 'q') $true 60000
Test-Text 'arm64/eventstop-syscall' $armsvc 'ISA stopped \(syscall\)' $true
Test-Text 'arm64/eventstop-syscall-info' $armsvc 'last SVC: nr=64'

# --- x86-64 native debugger regression ----------------------------------
$x86 = Run-Bochs (Join-Path $td 'bochsrc.x86-dbg') 'dbg-x86' @(
  'r', 'x /16xb 0x0', 'xp /16xb 0x0',
  'setpmem 0x2000 4 0x11223344', 'x /4xb 0x2000',
  'page 0x0', 'tlb 0x0', 'info cpu', 'info tab', 'info idt',
  'info tlb', 'info device', 'crc 0x0 0x10', 'u', 'info pipeline', 'q') $true 30000
Test-Text 'x86/registers' $x86 'rip'
Test-Text 'x86/mem-write-readback' $x86 '0x44\s+0x33\s+0x22\s+0x11' $true
Test-Text 'x86/page-native' $x86 'linear page'
Test-Text 'x86/tlb-native' $x86 'ITLB.entry'
Test-Text 'x86/info-tlb-guard' $x86 'only available for interpreter backends'
Test-Text 'x86/idt-native' $x86 'Interrupt Descriptor Table'
Test-Text 'x86/device-native' $x86 'devices supported by'
Test-Text 'x86/crc' $x86 '0x[0-9a-f]{8}' $true
Test-Text 'x86/disasm' $x86 'jmpf'
Test-Text 'x86/pipeline' $x86 'Pipeline: isa=x86'

$xg = Run-Bochs (Join-Path $td 'bochsrc.x86-dbg') 'dbg-x86-vwatch' @(
  'vwatch read 0x0', 'vwatch write 0x0 4', 'q') $true 30000
Test-Text 'x86/vwatch-guard' $xg 'virtual watchpoints are only available for interpreter backends'

# --- optional Linux end-to-end boots ------------------------------------
if ($IncludeLinuxBoots) {
  Test-LinuxBoot 'loongarch64-initramfs' (Join-Path $td 'bochsrc.la64-linux') `
    'virt_loong_linux' 'BOCHS-LA64-LOGIN' $LoongBootTimeoutSec
  Test-LinuxBoot 'linxisa-initramfs' (Join-Path $td 'bochsrc.linx-linux-login.nogui') `
    'virt_linx' 'REGRESS-OK' $LinxBootTimeoutSec `
    @{ LINX_BOCHS_UART_CMD = "root`nlinx`nid`necho REGRESS-OK`necho DONE" }
}

Write-Host ''
$summary = 'SUMMARY: ' + $script:pass + ' passed, ' + $script:fail + ' failed'
Write-Host $summary
$summaryLine = (Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + ' | ' + $summary + ' | exe=' + $exe
Add-Content -Path (Join-Path $testsDir 'test_all-summary.txt') -Value $summaryLine -Encoding ASCII

# Keep all emulator logs under logs/: console logs are written to the repo root
# by the machine layer, bochsrc `log:` directives write next to their config.
foreach ($f in Get-ChildItem $root -File -Filter 'bochs-console-*.log' -ErrorAction SilentlyContinue) {
  Archive-Log $f.FullName $logsDir
}
foreach ($f in Get-ChildItem $root -File -Filter 'bochsout-*.txt' -ErrorAction SilentlyContinue) {
  Archive-Log $f.FullName $logsDir
}
$tdLogsDir = Join-Path $logsDir 'test-debian'
foreach ($f in Get-ChildItem $td -File -Filter 'bochs-console-*.log' -ErrorAction SilentlyContinue) {
  Archive-Log $f.FullName $tdLogsDir
}
foreach ($f in Get-ChildItem $td -File -Filter 'bochsout-*.txt' -ErrorAction SilentlyContinue) {
  Archive-Log $f.FullName $tdLogsDir
}
$fdt = Join-Path $root 'fdt-virt-arm.dtb'
if (Test-Path $fdt) {
  Move-Item -LiteralPath $fdt -Destination $testsDir -Force
}

if ($script:haveTranscript) {
  try { Stop-Transcript | Out-Null } catch { }
}
if ($script:fail -gt 0) { exit 1 } else { exit 0 }


