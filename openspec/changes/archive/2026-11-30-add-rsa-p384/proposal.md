# Proposal

## Why

The TLS/HTTP stack added in `add-tls-support` and `add-http-client` can only
validate certificate chains whose keys and signatures are entirely P-256 ECDSA
with ecdsa-with-SHA256. Real-world HTTPS chains — GitHub included — use RSA
roots and P-384 ECDSA intermediates, so end-to-end HTTPS to real servers fails
certificate validation. Extending the crypto module to verify RSA and P-384
ECDSA signatures makes the TLS client interoperable with public CAs.

## What Changes

- Add RSA (PKCS#1 v1.5) public-key signature verification for SHA-256,
  SHA-384, and SHA-512 hashes.
- Add NIST P-384 (secp384r1) point arithmetic and ECDSA verification with
  ecdsa-with-SHA384 signatures.
- Extend the X.509 parser and chain validator to accept RSA and P-384 EC
  public keys and their signature algorithms.
- Populate the embedded root CA store with common public roots (DigiCert,
  ISRG Root X1, GlobalSign, Amazon Root CA 1, …) via the build-time generator,
  now that those roots can be parsed and verified.

## Capabilities

### New Capabilities
<!-- none -->

### Modified Capabilities
- `crypto`: extend signature verification and certificate parsing to support
  RSA (PKCS#1 v1.5) and NIST P-384 ECDSA in addition to P-256 ECDSA.

## Impact

- `src/crypto/` gains RSA and P-384 implementations; `bignumber` already
  supports the required widths (up to 1024-bit).
- `fun_crypto_x509_parse` / `fun_crypto_x509_validate_chain*` accept RSA and
  P-384 chains.
- New `certs/ca-bundle.pem` and generated `src/crypto/tls_root_certs.c`
  (currently an empty placeholder).
- Non-goals: RSA key generation, RSA encryption/decryption, P-521/other curves,
  EdDSA, and client certificates.
