@ECHO OFF

REM github-fetch demo - Windows AMD64 build
REM Dependencies: http, network, tls, crypto, async, config, filesystem,
REM               string, console, memory, random, timing

gcc ^
    --std=c17 -O2 ^
    -I ../../include ^
    demo.c ^
    ../../src/dns/dns.c ^
    ../../src/http/http.c ^
    ../../src/network/network.c ^
    ../../arch/network/windows-amd64/network.c ^
    ../../src/async/async.c ^
    ../../arch/async/windows-amd64/async.c ^
    ../../src/config/config.c ^
    ../../src/stream/streamFromFile.c ^
    ../../src/stream/streamRead.c ^
    ../../arch/file/windows-amd64/fileRead.c ^
    ../../arch/file/windows-amd64/fileReadMmap.c ^
    ../../arch/file/windows-amd64/fileReadRing.c ^
    ../../arch/file/windows-amd64/fileWrite.c ^
    ../../arch/file/windows-amd64/fileWriteMmap.c ^
    ../../arch/file/windows-amd64/fileWriteRing.c ^
    ../../arch/file/windows-amd64/fileHandle.c ^
    ../../src/config/iniParser.c ^
    ../../src/config/iniWriter.c ^
    ../../arch/config/windows-amd64/iniReplace.c ^
    ../../src/config/cliParser.c ^
    ../../arch/config/windows-amd64/env.c ^
    ../../src/filesystem/path.c ^
    ../../src/filesystem/file_exists.c ^
    ../../src/filesystem/directory.c ^
    ../../arch/filesystem/windows-amd64/path.c ^
    ../../arch/filesystem/windows-amd64/file_exists.c ^
    ../../arch/filesystem/windows-amd64/directory.c ^
    ../../src/hashmap/hashmap.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringValidation.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringTemplate.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../src/tls/tls_prf.c ^
    ../../src/tls/tls_record.c ^
    ../../src/tls/tls_keys.c ^
    ../../src/tls/tls_handshake.c ^
    ../../src/tls/tls_default_roots.c ^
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
    ../../arch/timing/windows-amd64/timing.c ^
    -lws2_32 -lmswsock -ladvapi32 ^
    -o github-fetch.exe

if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

echo Build successful! Run: github-fetch.exe [host]
exit /b 0