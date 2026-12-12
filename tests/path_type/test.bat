@echo off
REM Run every path_type test executable. The shared test runner executes
REM test.exe (or test.bat when present) for each test directory.
setlocal
cd /d "%~dp0"

.\test.exe || exit /b 1
.\test_path_operations.exe || exit /b 1
.\test_path_component_access.exe || exit /b 1

exit /b 0