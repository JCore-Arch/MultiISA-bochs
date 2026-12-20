@REM SPDX-License-Identifier: BSD-3-Clause
@REM Copyright (c) 2026, jianglijia
@echo off
rem Locate Visual Studio's vcvars64.bat without a hard-coded install path.
rem Order: VSINSTALLDIR (if the caller already set it), vswhere, common
rem versioned locations under Program Files.
setlocal enabledelayedexpansion
if defined VSINSTALLDIR if exist "%VSINSTALLDIR%VC\Auxiliary\Build\vcvars64.bat" (
  call "%VSINSTALLDIR%VC\Auxiliary\Build\vcvars64.bat"
  exit /b %ERRORLEVEL%
)
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
  for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    if exist "%%i\VC\Auxiliary\Build\vcvars64.bat" (
      call "%%i\VC\Auxiliary\Build\vcvars64.bat"
      exit /b %ERRORLEVEL%
    )
  )
)
for %%e in (Enterprise Professional Community BuildTools) do (
  if exist "%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat" (
    call "%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat"
    exit /b %ERRORLEVEL%
  )
)
echo msvc_env: vcvars64.bat not found; install Visual Studio Build Tools or set VSINSTALLDIR. 1>&2
exit /b 1
