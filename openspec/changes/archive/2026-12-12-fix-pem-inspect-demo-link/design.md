# Design

## Context

See `proposal.md` — Why. The relevant mechanics:

- `demos/pem-inspect/demo.c` calls only the PEM/X.509 parsers
  (`fun_crypto_pem_parse`, `fun_crypto_x509_parse`), never chain validation,
  plus `fun_crypto_sha256` for the printed fingerprint. Its text output is
  fixed: it identifies only EC P-256 public keys and ecdsa-with-SHA256
  signatures, printing `unsupported`/`unknown` otherwise.
- Both platform build scripts enumerate translation units explicitly; there is
  no build system that follows includes or symbol references.
- `src/crypto/x509.c` is a single translation unit whose link-time external
  references are fixed regardless of which `x509.c` entry points the demo
  calls. A symbol scan of the file yields exactly five crypto externals:
  `fun_crypto_sha256`, `fun_crypto_sha384`, `fun_crypto_ecdsa_verify`,
  `fun_crypto_ecdsa_p384_verify`, `fun_crypto_rsa_verify`, and one non-crypto
  external, `fun_timing_now_unix` (already linked through
  `arch/timing/<platform>/timing.c`). `ec_p384.c` and `rsa.c` add only
  bignumber, which the script already links.
- `demos/github-fetch`, `tests/crypto`, `tests/tls`, `tests/http` and
  `tests/network` already list `sha256.c`, `sha384.c`, `ec_p256.c`,
  `ec_p384.c`, `rsa.c`, `x509.c`, `pem.c`; only `pem-inspect` omits the
  P-384/RSA-era units.
- The Linux script cannot compile at all before linking: `--std=c17` defines
  `__STRICT_ANSI__`, so glibc's `<time.h>` hides `clock_gettime` and
  `CLOCK_MONOTONIC`, and `arch/timing/linux-amd64/timing.c` fails. The
  repository's established fix is `-D_POSIX_C_SOURCE=200809L` alongside
  `--std=c17` (`tests/crypto`, `tests/tls`, `tests/http`, `tests/async`).
  `demos/github-fetch/build-linux-amd64.sh` has the same break; it is not
  touched by this change.

## Goals / Non-Goals

**Goals:**

- Make `pem-inspect` build and run on Windows and Linux with the smallest
  possible change, without touching library sources.
- Keep the demo's source list aligned with the other consumers of `x509.c`
  (same seven crypto units), so a future parser change that adds a unit does
  not silently break this demo alone.

**Non-Goals:**

- Adding a demos-wide build-all script or CI guard. Not tracked by this
  change; if wanted, it needs its own proposal.
- Refactoring `demo.c` (its hand-rolled number formatting and its
  P-256/ECDSA-only reporting are pre-existing; the latter is now stated as
  spec behavior instead of being widened here).
- Splitting `x509.c` into optional verification units.
- Fixing the equivalent Linux compile break in `demos/github-fetch`; it is
  unrelated to #17 and is reported separately.

## Decisions

**1. Add `sha384.c`, `ec_p384.c`, `rsa.c` rather than dropping `x509.c`.**

`demo.c` needs `fun_crypto_x509_parse`, which lives in `x509.c`. The parser
carries chain-validation helpers that reference the three missing units, so
they are a hard link-time dependency of the parser, not optional code.
Removing `x509.c` would remove the demo's core feature.

**2. Place the new units with the rest of the crypto block, matching the
other consumers.**

Both `tests/crypto` and `demos/github-fetch` list `sha384.c` immediately after
`sha256.c`; `github-fetch`, `tests/tls`, `tests/http` and `tests/network` then
place `ec_p384.c` and `rsa.c` next to `ec_p256.c`, while `tests/crypto` lists
`rsa.c` last, after `x509.c`/`pem.c`. The pem-inspect script keeps its existing
`pem.c`, `x509.c` order and gains `sha384.c` after `sha256.c` plus `ec_p384.c`
and `rsa.c` after `ec_p256.c`. Link order is irrelevant for these objects (no
cyclic references); the point is that the seven-unit set is identical to the
other scripts and additions land in the same relative place as in the majority
of them.

**3. Fix the Linux script in the same change, including the compile flag.**

The issue reported that `demos/pem-inspect` had no Linux script; the note is
stale — the script has existed since the demo was added (`4f45479`) and has
the same three omissions, so it cannot link either. It also cannot compile,
for a reason unrelated to #17. Leaving the script half-fixed would make the
"builds on Linux" requirement untestable and produce a second issue
immediately. `-D_POSIX_C_SOURCE=200809L` is the one-token, convention-matching
fix; the alternative (`--std=gnu17`) would diverge from every other Linux
script and silently enable GNU extensions.

**4. Refresh the dependency comments and README row instead of documenting the
old algorithm set.**

Both scripts' headers say "SHA-256/EC" and the README row says
`Crypto (PEM/X.509/SHA-256)` with a Windows-only command. Stale dependency
notes are what allowed this drift to go unnoticed, and the Linux path was
undocumented. Updating both costs a few lines and makes the declared
dependencies honest.

**5. No new automated test; verification is the build plus observed runs.**

The build script is the pass/fail gate for the defect and there is no test
harness for demos. `demos/validate-demo.bat` adds a cheap check that every
file named in the Windows script exists — it cannot detect a *missing* entry,
which is why the acceptance check for this change also runs both builds and
inspects the resulting output. A demos build-all guard was considered and
deferred (see Non-Goals).

**6. Track the script as executable and ignore the Linux binary.**

`build-linux-amd64.sh` is stored with mode `100644`, so the `./build-linux-amd64.sh`
command the README now documents would fail on a fresh Linux checkout (several
sibling demos have the same pre-existing mode; this one is corrected because
the change starts documenting the invocation). The Linux artifact
`demos/pem-inspect/pem-inspect` is not matched by the existing
`demos/*/demo` / `*.exe` ignore rules, so `.gitignore` gains
`demos/*/pem-inspect` to keep local builds out of the commit. Because
`core.autocrlf=true` is set repo-wide with no attributes file, a fresh
Windows checkout would give the script CRLF endings and break
`./build-linux-amd64.sh` under WSL, so `demos/pem-inspect/.gitattributes`
pins it to LF (same per-demo pattern as `demos/ini-config/.gitattributes`).

## Risks / Trade-offs

- **Platform coverage of verification** → Linux is verified by running the
  script and the binary in the local WSL `fedora` distro (gcc 14.2.1) against
  the same sources, not by inspection alone.
- **Silent re-drift when crypto gains units again** → The spec now requires
  both source lists to name the seven parser units, and the updated
  dependency comments give a reviewer the cue. A demos build-all guard
  remains a separate follow-up.
- **Link succeeds but demo output regresses** → The demo is executed against
  the bundled `sample.pem` (three ECDSA-SHA256/P-256 certificates) and its
  exit status and every printed field are checked, plus the missing-file and
  no-blocks error paths.
- **`-D_POSIX_C_SOURCE=200809L` changes what libc exposes** → The macro only
  enlarges the visible POSIX surface (it does not remove C17 features) and is
  already the repository norm for Linux builds; the demo uses no API that
  depends on strict-ISO visibility.
- **Pre-push vendoring noise** → Demos are not vendored into
  `fundamental-cli`; the vendored smoke test is still run per `AGENTS.md` and
  expected to be unaffected. A pre-existing failure there would be recorded,
  not "fixed" by this change.

## Migration Plan

Not applicable: no data, API or deployment surface changes. Rollback is
reverting the three file edits.