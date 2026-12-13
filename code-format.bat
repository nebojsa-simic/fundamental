@echo off
REM Rewrite every tracked C source and header in the committed clang-format
REM style. The file list comes from the Git index, so untracked, ignored and
REM vendored trees are never touched, and the script can be run at any time
REM without mixing unrelated formatting into the change in progress.
REM
REM For the non-destructive gate use check-format.bat.
REM See openspec/specs/format-gate/spec.md.

setlocal DisableDelayedExpansion

pushd "%~dp0"
if errorlevel 1 (
    echo Cannot enter the repository root: %~dp0
    exit /b 1
)

where clang-format >nul 2>nul
if errorlevel 1 (
    echo clang-format is not installed or not on PATH
    popd
    exit /b 1
)

set TOTAL=0
set FAILED=0

REM Paths come from the Git index. core.quotePath=false keeps non-ASCII names
REM raw instead of C-quoting them, and eol=| stops the default eol character
REM (a semicolon) from discarding a name that begins with one.
for /f "eol=| delims=" %%f in ('git -c "core.quotePath=false" ls-files -- "*.c" "*.h"') do (
    set /a TOTAL+=1
    if exist "%%f" (
        clang-format -i -style=file -- "%%f"
        if errorlevel 1 (
            echo Formatting failed: %%f
            set /a FAILED+=1
        )
    ) else (
        echo Missing from worktree: %%f
        set /a FAILED+=1
    )
)

if %TOTAL% equ 0 (
    echo No tracked C sources or headers found - is this a Git checkout?
    popd
    exit /b 1
)

if %FAILED% neq 0 (
    echo Some files could not be formatted
    popd
    exit /b 1
)

echo Formatted %TOTAL% files
popd
exit /b 0
