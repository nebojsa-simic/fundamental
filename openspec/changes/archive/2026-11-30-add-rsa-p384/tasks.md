# Tasks

## 1. RSA signature verification

- [x] 1.1 Add `src/crypto/rsa.c` with PKCS#1 v1.5 verification over
  SHA-256/384/512; verify against NIST/RFC RSA signature vectors in
  `tests/crypto`
- [x] 1.2 Add modular exponentiation to `bignumber`; verify with a known
  exponentiation vector

## 2. P-384 ECDSA

- [x] 2.1 Add `src/crypto/ec_p384.c` (point ops + scalar multiply on
  secp384r1) and a P-384 public-key API; verify `2*G` and a known ECDSA vector
  in `tests/crypto`
- [x] 2.2 Declare P-384 API in `include/fundamental/crypto/crypto.h`; verify
  `-nostdlib` compilation

## 3. X.509 / chain validation

- [x] 3.1 Extend the X.509 parser to accept RSA and P-384 EC public keys and
  the RSA/P-384 signature algorithms; verify parsing of RSA-signed and P-384
  test certificates in `tests/crypto`
- [x] 3.2 Extend chain validation to RSA and P-384 signatures; verify a
  mixed P-384+RSA chain validates in `tests/crypto`

## 4. Root CA store

- [x] 4.1 Add `certs/ca-bundle.pem` with ~10 public root CAs and
  `scripts/generate-root-certs.c`; verify the generator emits valid C
- [x] 4.2 Generate and check in `src/crypto/tls_root_certs.c`; verify it
  compiles and each root parses

## 5. Integration

- [x] 5.1 Update `tests/tls`/`tests/crypto` build scripts for new sources;
  verify the Windows test suite runs green
- [x] 5.2 Verify a live HTTPS GET to a public host (e.g. GitHub) completes
  through `fun_http_get`

## Workflow follow-up

- Archive the change after review and QA gates pass.

