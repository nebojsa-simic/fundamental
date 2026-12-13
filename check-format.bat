@echo off
REM Fail when a tracked C source or header does not match the committed
REM clang-format style. clang-format runs in dry-run mode, so no file is
REM written; the script is the gate a commit hook or CI job can call.
REM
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
set UNCLEAN=0

REM Paths come from the Git index. core.quotePath=false keeps non-ASCII names
REM raw instead of C-quoting them, and eol=| stops the default eol character
REM (a semicolon) from discarding a name that begins with one.
for /f "eol=| delims=" %%f in ('git -c "core.quotePath=false" ls-files -- "*.c" "*.h"') do (
    set /a TOTAL+=1
    if exist "%%f" (
        clang-format --dry-run --Werror -style=file -- "%%f" >nul 2>nul
        if errorlevel 1 (
            echo Not clang-format clean: %%f
            set /a UNCLEAN+=1
        )
    ) else (
        echo Missing from worktree: %%f
        set /a UNCLEAN+=1
    )
)

if %TOTAL% equ 0 (
    echo No tracked C sources or headers found - is this a Git checkout?
    popd
    exit /b 1
)

if %UNCLEAN% neq 0 (
    echo %UNCLEAN% of %TOTAL% files need clang-format - run code-format.bat
    popd
    exit /b 1
)

echo Format check passed ^(%TOTAL% files^)
popd
exit /b 0
