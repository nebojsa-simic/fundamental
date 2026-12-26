@ECHO OFF
REM Validates demo directory before build
REM Usage: cd demos\<name> && ..\validate-demo.bat

setlocal enabledelayedexpansion
set ERROR_COUNT=0

echo [INFO] Validating demo directory: %CD%
echo.

REM Check demo entry point exists (demo.c or main.c)
set SRC=demo.c
if not exist demo.c if exist main.c set SRC=main.c
if not exist demo.c if not exist main.c (
    echo [ERROR] No demo entry point ^(demo.c or main.c^) found in current directory
    set SRC=
    set /A ERROR_COUNT+=1
)

REM Check build script exists
IF NOT EXIST build-windows-amd64.bat (
    echo [ERROR] build-windows-amd64.bat not found
    SET /A ERROR_COUNT+=1
)

REM Extract source files from build script and verify they exist.
REM Use delayed expansion: build scripts continue lines with ^, and expanding
REM %%L directly inside a FOR set lets that caret escape the closing paren.
REM Skip comment and echo/printf lines so a .c word in prose (for example in
REM a comment or an error message) is not treated as a source file.
echo [INFO] Checking source file references...
IF EXIST build-windows-amd64.bat (
    FOR /F "usebackq tokens=*" %%L IN (`findstr /R "\.c" build-windows-amd64.bat`) DO (
        SET "LINE=%%L"
        SET "LINE=!LINE:^=!"
        FOR /F "tokens=1" %%A IN ("!LINE!") DO SET "FIRST=%%A"
        IF /I NOT "!FIRST!"=="REM" IF /I NOT "!FIRST!"=="::" IF /I NOT "!FIRST!"=="echo" IF /I NOT "!FIRST!"=="printf" (
            FOR %%S IN (!LINE!) DO (
                IF /I "%%~xS"==".c" (
                    IF NOT EXIST "%%S" (
                        echo [ERROR] Source file not found: %%S
                        SET /A ERROR_COUNT+=1
                    )
                )
            )
        )
    )
)

REM Check for common wrong patterns in the entry point. These checks deliberately
REM run outside a parenthesized IF block: the literal "(" in the findstr pattern
REM would otherwise be treated as a block delimiter and break cmd's parser.
if not defined SRC goto skip_pattern_checks

findstr /C:"fun_file_read(" %SRC% >nul 2>&1
IF NOT ERRORLEVEL 1 (
    echo [ERROR] Wrong API: fun_file_read^(^) - use fun_read_file_in_memory^(Read^)
    echo [HINT] See include/fundamental/file/file.h
    SET /A ERROR_COUNT+=1
)

findstr /C:"src/file/file.c" %SRC% >nul 2>&1
IF NOT ERRORLEVEL 1 (
    echo [ERROR] Wrong path: src/file/file.c does not exist
    echo [HINT] File I/O is in arch/file/^<platform^>/
    SET /A ERROR_COUNT+=1
)

findstr /C:"arch/filesystem/windows-amd64/file.c" %SRC% >nul 2>&1
IF NOT ERRORLEVEL 1 (
    echo [ERROR] Wrong path: arch/filesystem/windows-amd64/file.c does not exist
    echo [HINT] Use arch/file/windows-amd64/fileRead.c
    SET /A ERROR_COUNT+=1
)

:skip_pattern_checks

REM Check headers referenced in the entry point exist. Extract the
REM "fundamental/..." path from a quoted or angle-bracket include and verify it
REM resolves, so quoted includes are checked the same way the .sh does.
IF DEFINED SRC (
    FOR /F "delims=" %%L IN ('findstr /R "#include.*fundamental" %SRC% 2^>nul') DO (
        SET "LINE=%%L"
        SET "HDR=!LINE:*fundamental/=fundamental/!"
        SET HDR=!HDR:"=!
        SET "HDR=!HDR:>=!"
        IF NOT EXIST "..\..\include\!HDR!" (
            echo [ERROR] Header not found: ..\..\include\!HDR!
            SET /A ERROR_COUNT+=1
        )
    )
)

REM Summary
echo.
IF %ERROR_COUNT% GTR 0 (
    echo ========================================================
    echo [FAILED] %ERROR_COUNT% error^(s^) found - FIX BEFORE BUILDING
    echo ========================================================
    echo.
    echo [HINT] Read the checklist in AGENTS.md section:
    echo        "Before Writing Demo/Test Code"
    echo.
    echo [HINT] Read existing tests: tests/^<module^>/build-windows-amd64.bat
    echo.
    echo [HINT] Read headers: include/fundamental/^<module^>/^<module^>.h
    echo.
    endlocal
    exit /b 1
) ELSE (
    echo ========================================================
    echo [OK] Validation passed - ready to build
    echo ========================================================
    endlocal
    exit /b 0
)
