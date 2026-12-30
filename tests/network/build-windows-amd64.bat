@echo off
REM Build script for network module tests - Windows AMD64

setlocal enabledelayedexpansion

REM Get the directory of this script
set SCRIPT_DIR=%~dp0
set PROJECT_ROOT=%SCRIPT_DIR%..\..

REM Compiler (use gcc from mingw which has its own toolchain)
set CC=gcc

REM Compiler flags
set CFLAGS=-I%PROJECT_ROOT%\include -I%PROJECT_ROOT%\tests -Wall -Wextra -g -Os

REM Source files
set SOURCES=^
    %SCRIPT_DIR%test_network.c ^
    %PROJECT_ROOT%\tests\test_peer_windows-amd64.c ^
    %PROJECT_ROOT%\src\network\network.c ^
    %PROJECT_ROOT%\arch\network\windows-amd64\network.c ^
    %PROJECT_ROOT%\src\async\async.c ^
    %PROJECT_ROOT%\arch\async\windows-amd64\async.c ^
    %PROJECT_ROOT%\src\config\config.c ^
    %PROJECT_ROOT%\src\stream\streamFromFile.c ^
    %PROJECT_ROOT%\src\stream\streamRead.c ^
    %PROJECT_ROOT%\arch\file\windows-amd64\fileRead.c ^
    %PROJECT_ROOT%\arch\file\windows-amd64\fileReadMmap.c ^
    %PROJECT_ROOT%\arch\file\windows-amd64\fileReadRing.c ^
    %PROJECT_ROOT%\arch\file\windows-amd64\fileWrite.c ^
    %PROJECT_ROOT%\arch\file\windows-amd64\fileWriteMmap.c ^
    %PROJECT_ROOT%\arch\file\windows-amd64\fileWriteRing.c ^
    %PROJECT_ROOT%\arch\file\windows-amd64\fileHandle.c ^
    %PROJECT_ROOT%\src\config\iniParser.c ^
    %PROJECT_ROOT%\src\config\iniWriter.c ^
    %PROJECT_ROOT%\arch\config\windows-amd64\iniReplace.c ^
    %PROJECT_ROOT%\src\config\cliParser.c ^
    %PROJECT_ROOT%\arch\config\windows-amd64\env.c ^
    %PROJECT_ROOT%\src\filesystem\path.c ^
    %PROJECT_ROOT%\src\filesystem\file_exists.c ^
    %PROJECT_ROOT%\src\filesystem\directory.c ^
    %PROJECT_ROOT%\arch\filesystem\windows-amd64\path.c ^
    %PROJECT_ROOT%\arch\filesystem\windows-amd64\file_exists.c ^
    %PROJECT_ROOT%\arch\filesystem\windows-amd64\directory.c ^
    %PROJECT_ROOT%\src\hashmap\hashmap.c ^
    %PROJECT_ROOT%\arch\memory\windows-amd64\memory.c ^
    %PROJECT_ROOT%\src\string\stringOperations.c ^
    %PROJECT_ROOT%\src\string\stringValidation.c ^
    %PROJECT_ROOT%\src\console\console.c ^
    %PROJECT_ROOT%\arch\console\windows-amd64\console.c ^
    %PROJECT_ROOT%\src\string\stringConversion.c ^
    %PROJECT_ROOT%\src\tls\tls_prf.c ^
    %PROJECT_ROOT%\src\tls\tls_record.c ^
    %PROJECT_ROOT%\src\tls\tls_keys.c ^
    %PROJECT_ROOT%\src\tls\tls_handshake.c ^
    %PROJECT_ROOT%\src\tls\tls_default_roots.c ^
    %PROJECT_ROOT%\src\crypto\tls_root_certs.c ^
    %PROJECT_ROOT%\src\crypto\sha256.c ^
    %PROJECT_ROOT%\src\crypto\sha384.c ^
    %PROJECT_ROOT%\src\crypto\hmac.c ^
    %PROJECT_ROOT%\src\crypto\aes.c ^
    %PROJECT_ROOT%\src\crypto\aes_gcm.c ^
    %PROJECT_ROOT%\src\crypto\ec_p256.c ^
    %PROJECT_ROOT%\src\crypto\ec_p384.c ^
    %PROJECT_ROOT%\src\crypto\rsa.c ^
    %PROJECT_ROOT%\src\crypto\x509.c ^
    %PROJECT_ROOT%\src\crypto\pem.c ^
    %PROJECT_ROOT%\src\bignumber\bignumber.c ^
    %PROJECT_ROOT%\src\random\random.c ^
    %PROJECT_ROOT%\arch\timing\windows-amd64\timing.c

REM Build
echo Building network tests...
%CC% -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c %CFLAGS% %SOURCES% -o %SCRIPT_DIR%test.exe -lws2_32 -lmswsock -ladvapi32 -lkernel32

if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

echo Build successful!
exit /b 0
