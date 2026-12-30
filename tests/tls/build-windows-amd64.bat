@ECHO OFF

REM Compile TLS unit tests
gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os ^
    -I ../../include ^
    test_tls.c ^
    ../../src/tls/tls_prf.c ^
    ../../src/tls/tls_record.c ^
    ../../src/tls/tls_keys.c ^
    ../../src/tls/tls_handshake.c ^
    ../../src/crypto/tls_root_certs.c ^
    ../../src/crypto/sha256.c ^
    ../../src/crypto/sha384.c ^
    ../../src/crypto/hmac.c ^
    ../../src/crypto/aes.c ^
    ../../src/crypto/aes_gcm.c ^
    ../../src/crypto/ec_p256.c ^
    ../../src/crypto/ec_p384.c ^
    ../../src/crypto/rsa.c ^
    ../../src/crypto/x509.c ^
    ../../src/crypto/pem.c ^
    ../../src/bignumber/bignumber.c ^
    ../../src/random/random.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../arch/timing/windows-amd64/timing.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringOperations.c ^
    -o test.exe -lkernel32

if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

echo Build successful!
exit /b 0