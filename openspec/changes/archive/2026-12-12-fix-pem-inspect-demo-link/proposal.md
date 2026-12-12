# Proposal

## Why

GitHub issue #17
(https://github.com/nebojsa-simic/fundamental/issues/17): the `pem-inspect`
demo does not link on Windows. Its build script compiles `src/crypto/x509.c`
but not the SHA-384, P-384 and RSA units that `x509.c` references, so the
compile succeeds and the link fails with `undefined reference to
fun_crypto_sha384`, `fun_crypto_ecdsa_p384_verify` and
`fun_crypto_rsa_verify`.

The defect is pre-existing: `x509.c` gained P-384/RSA verification support
when that crypto landed (`1d93b82`), and the demo's source list was never
updated. The demo cannot be built or run at all, so the documented
`pem-inspect` workflow in `demos/README.md` is broken.

Running the Linux script during exploration exposed a second, independent
break in the same file: it compiles with strict `--std=c17`, under which
glibc hides `clock_gettime`/`CLOCK_MONOTONIC`, so
`arch/timing/linux-amd64/timing.c` does not compile before the linker is even
reached.

## What Changes

- Add the three missing crypto units — `sha384.c`, `ec_p384.c`, `rsa.c` —
  to the `pem-inspect` Windows build script's source list, completing the
  dependency closure of `x509.c`.
- Apply the identical source-list fix to
  `demos/pem-inspect/build-linux-amd64.sh`. The issue's note that no Linux
  script exists is stale: it has existed since the demo was added (`4f45479`)
  and carries the same three omissions.
- Add `-D_POSIX_C_SOURCE=200809L` to the Linux compile flags so the demo
  compiles, matching the convention already used by `tests/crypto`,
  `tests/tls`, `tests/http` and `tests/async`.
- Track `demos/pem-inspect/build-linux-amd64.sh` with the executable bit and
  pin it to LF line endings (`demos/pem-inspect/.gitattributes`) so the
  documented `./build-linux-amd64.sh` invocation works on a fresh checkout on
  both platforms, and ignore the demo's Linux binary
  (`demos/*/pem-inspect`) so a local build does not leave an untracked file.
- Refresh the dependency notes in both scripts' header comments and the
  `pem-inspect` row in `demos/README.md` so they name the algorithms the
  demo actually links (SHA-256/384, EC P-256/P-384, RSA) and both platform
  commands.

No library, arch, test or demo `demo.c` source changes. The demo's runtime
output and exit codes are unchanged; only its ability to build is restored.

Explicitly out of scope: `demos/github-fetch/build-linux-amd64.sh` has the
same strict-C17/`clock_gettime` break, but it is unrelated to #17 and is
reported separately rather than fixed here.

## Capabilities

### New Capabilities

- `pem-inspect`: the PEM/X.509 certificate inspector demo at
  `demos/pem-inspect/` — what it prints and how it fails when run, and that
  it must build from both platform build scripts with the crypto source set
  its parser needs.

### Modified Capabilities

None. No existing capability's requirements change; the crypto units keep
their current behavior.

## Impact

- `demos/pem-inspect/build-windows-amd64.bat` — three sources added, header
  comment updated.
- `demos/pem-inspect/build-linux-amd64.sh` — same three sources, feature-test
  macro added, header comment updated.
- `demos/README.md` — the `pem-inspect` row's "Modules Demonstrated" cell and
  its documented build/run command.
- `.gitignore` — one entry for the demo's Linux binary.
- `demos/pem-inspect/.gitattributes` — new file pinning the Linux build script
  to LF line endings.
- File modes — `build-linux-amd64.sh` gains the executable bit.
- No API, ABI, library, test-suite or runtime behavior changes. The only
  side effect is that a previously unbuildable demo now builds and runs on
  both platforms.