@echo off
setlocal

pushd "%~dp0"
if errorlevel 1 (
    echo Cannot enter the repository root: %~dp0
    exit /b 1
)

set "PS_EXE=pwsh"
where pwsh >nul 2>nul
if errorlevel 1 set "PS_EXE=powershell"

%PS_EXE% -NoProfile -File run-demos-windows-amd64.ps1
set "RESULT=%ERRORLEVEL%"

popd
exit /b %RESULT%
