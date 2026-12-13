@echo off
setlocal enabledelayedexpansion

pushd "%~dp0"
if errorlevel 1 (
    echo Cannot enter the repository root: %~dp0
    exit /b 1
)

set FAILED=
set FAILEDCOUNT=0
set PASSED=0
set SKIPPED=0

for /D %%d in (tests\*) do (
    set "SUITE=%%~nxd"
    set "LABEL=tests/!SUITE!"
    set "RUNNER="
    if exist "%%d\build-windows-amd64.bat" (
        echo Compiling tests in !LABEL!
        REM Delete by absolute path, before changing directory, so a failed
        REM pushd can never delete a file in the wrong suite.
        if exist "%%d\test.exe" del /q "%%d\test.exe" 2>nul
        pushd "%%d"
        if !errorlevel! neq 0 (
            echo FAILED ^(build^) !LABEL! - cannot enter the suite directory
            set "FAILED=!FAILED! !LABEL![build]"
            set /a FAILEDCOUNT+=1
        ) else (
            call .\build-windows-amd64.bat
            if !errorlevel! neq 0 (
                echo FAILED ^(build^) !LABEL!
                set "FAILED=!FAILED! !LABEL![build]"
                set /a FAILEDCOUNT+=1
            ) else (
                if exist .\test.bat set "RUNNER=.\test.bat"
                if exist .\test.exe if not defined RUNNER set "RUNNER=.\test.exe"
                if defined RUNNER (
                    call !RUNNER!
                    if !errorlevel! neq 0 (
                        echo FAILED ^(test^) !LABEL!
                        set "FAILED=!FAILED! !LABEL![test]"
                        set /a FAILEDCOUNT+=1
                    ) else (
                        set /a PASSED+=1
                    )
                ) else (
                    echo Skipping !LABEL! - build produced no test binary
                    set /a SKIPPED+=1
                )
            )
            popd
        )
    ) else (
        echo Skipping !LABEL! - no build-windows-amd64.bat
        set /a SKIPPED+=1
    )
)

echo.
echo === Test suite summary ===
if !FAILEDCOUNT! gtr 0 (
    echo Failed suites:
    for %%f in (!FAILED!) do echo   - %%f
    echo passed=!PASSED! failed=!FAILEDCOUNT! skipped=!SKIPPED!
    popd
    exit /b 1
)
if !PASSED! equ 0 (
    echo No test suite was run - check the tests directory
    popd
    exit /b 1
)
echo passed=!PASSED! failed=0 skipped=!SKIPPED!
echo All tests completed successfully
popd
exit /b 0
