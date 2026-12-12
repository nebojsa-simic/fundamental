# Tasks

## 1. Windows build script

- [x] 1.1 In `demos/pem-inspect/build-windows-amd64.bat`, add
  `../../src/crypto/sha384.c ^` immediately after `sha256.c`, and
  `../../src/crypto/ec_p384.c ^` plus `../../src/crypto/rsa.c ^` immediately
  after `ec_p256.c`; update the `REM Dependencies` header to name
  SHA-256/384, EC P-256/P-384 and RSA. Verify from the repository root with
  `grep -o 'crypto/[a-z0-9_]*\.c' demos/pem-inspect/build-windows-amd64.bat`
  that the list contains exactly `pem.c`, `x509.c`, `sha256.c`, `sha384.c`,
  `ec_p256.c`, `ec_p384.c`, `rsa.c`
- [x] 1.2 From `demos/pem-inspect/`, run `..\validate-demo.bat` and verify it
  prints `[OK] Validation passed` with zero errors
- [x] 1.3 From `demos/pem-inspect/`, run `build-windows-amd64.bat`, then
  `echo %ERRORLEVEL%`; verify the build prints `Build successful!`, exits 0,
  emits no `undefined reference`, and leaves `pem-inspect.exe` present

## 2. Linux build script

- [x] 2.1 In `demos/pem-inspect/build-linux-amd64.sh`, add
  `"$ROOT/src/crypto/sha384.c"` after `sha256.c` and
  `"$ROOT/src/crypto/ec_p384.c"` plus `"$ROOT/src/crypto/rsa.c"` after
  `ec_p256.c`; add `-D_POSIX_C_SOURCE=200809L` to the `gcc` flags next to
  `--std=c17`; update the dependency header comment. Verify the file stays
  executable and that, from the repository root,
  `grep -o 'crypto/[a-z0-9_]*\.c' demos/pem-inspect/build-linux-amd64.sh`
  lists the same seven crypto units as the Windows script. Verify with
  `git ls-files -s demos/pem-inspect/build-linux-amd64.sh` that the script is
  tracked as mode `100755`, and add
  `demos/pem-inspect/.gitattributes` containing
  `build-linux-amd64.sh text eol=lf` so a Windows checkout keeps LF endings
- [x] 2.2 Run the script under WSL `fedora` from the repository root:
  `wsl --cd "<repo>\demos\pem-inspect" -d fedora bash -lc './build-linux-amd64.sh; echo EXIT=$?; test -x ./pem-inspect'`;
  verify it prints `Build successful!`, `EXIT=0`, and the binary exists
- [x] 2.3 Delete the generated `pem-inspect` Linux binary and
  `pem-inspect.exe` from `demos/pem-inspect/` after the behavior checks, and
  verify `git status --short` lists no untracked build artifacts (the Linux
  binary is now matched by `demos/*/pem-inspect` in `.gitignore`)

## 3. Documentation

- [x] 3.1 Update the `pem-inspect` row in `demos/README.md`: keep the
  existing "Modules Demonstrated" entries (`File I/O`, `Filesystem`,
  `Console`) and expand the crypto entry to
  `Crypto (PEM, X.509, SHA-256/384, EC P-256/P-384, RSA)`; state both
  platform commands (`build-windows-amd64.bat` → `pem-inspect.exe` and
  `build-linux-amd64.sh` → `pem-inspect`)
- [x] 3.2 Verify the documented commands match reality: both script names
  exist in `demos/pem-inspect/`, and each command's output binary name equals
  the file the corresponding script produces

## 4. Demo behavior verification

- [x] 4.1 From `demos/pem-inspect/`, run `./pem-inspect.exe sample.pem` and
  verify exit status 0 plus all printed fields: `File:`, `Size:`,
  `Certificates: 3`, per-certificate `[n/3]`, `Subject:`, `Issuer:`,
  `Valid from:`, `Valid until:`, `CA:`, `SAN DNS:`,
  `Public key:    EC P-256`, `Signature:     ecdsa-with-SHA256`,
  `DER size:`, `SHA-256:`, and the trailing `Done.`
- [x] 4.2 From `demos/pem-inspect/`, run the demo with a path that does not
  exist and verify it prints an error and exits non-zero
- [x] 4.3 Create a readable, non-empty PEM file with no certificate block
  outside the repository (for example under `%TEMP%` containing one text
  line), run the demo against it, and verify it prints
  `No 'BEGIN CERTIFICATE' blocks found` and exits non-zero
- [x] 4.4 From `demos/pem-inspect/`, run the demo with no arguments and
  verify it inspects `sample.pem` (prints `File: sample.pem`) and exits 0
- [x] 4.5 Run `./pem-inspect sample.pem` from the WSL Linux build and verify
  it prints the same `File:`, `Certificates:`, `Subject:`, `Signature:` and
  `SHA-256:` values as the Windows run and exits 0
- [x] 4.6 Create a PEM file outside the repository whose certificate body
  decodes to non-DER bytes (for example base64 `AAAA`), run the demo against
  it, and verify it prints `[1] parse error (code`, then `Done.`, and exits
  0 (spec scenario "Unparseable certificate block")
- [x] 4.7 Verify by inspection that the demo reports `unsupported`/`unknown`
  for certificates outside the EC P-256 / ecdsa-with-SHA256 subset, by reading
  the `Public key:` and `Signature:` branches in `demos/pem-inspect/demo.c`
  (no P-384/RSA fixture is created; the spec scenario "Certificate outside
  the identified subset" is satisfied by that code path and is a documented
  non-goal to widen)
- [x] 4.8 Create a zero-byte file outside the repository, run the demo
  against it, and verify it prints `File is empty` and exits non-zero
- [x] 4.9 Create one bundle with 129 certificate blocks and one file larger
  than 4 MiB outside the repository, run the demo against each, and verify
  it prints `Too many certificates for this demo` / `File is larger than the
  4 MiB demo limit` and exits non-zero
- [x] 4.10 Create two malformed-framing bundles outside the repository (one
  with an invalid base64 body, one `BEGIN` without `END`), run the demo
  against each, and verify it prints `PEM parsing failed (malformed PEM or
  certificate too large)` and exits non-zero (spec scenario "Malformed PEM
  framing")

## 5. Change validation

- [x] 5.1 Run `openspec validate fix-pem-inspect-demo-link --strict` from the
  repository root and verify it reports the change as valid

## Workflow follow-up

- Run the `AGENTS.md` pre-push gate: vendor into `../fundamental-cli` with
  `bash vendor-fundamental.sh` (only the `.sh` exists; run it from Git Bash or
  WSL) and run `smoke-test-windows-amd64.bat`; record the result even though
  demos are not vendored. Completion signal: both commands reported with their
  exit status.
- Archive the change with the OpenSpec CLI after review, QA and security
  review are green, then commit and push. Completion signal: archive
  directory created, specs synced, commit hash and push result reported.
- Report the pre-existing `demos/github-fetch` Linux compile break
  (`clock_gettime` under strict C17) to the user as a follow-up; do not fix it
  in this change.