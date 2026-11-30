# Design

## Context

See proposal.md — Why. The crypto module is pure freestanding C
(`src/crypto/`) built on a variable-width big-number module (up to 1024-bit).
TLS only needs signature *verification*: no key generation, encryption, or
signing. The X.509 parser (`src/crypto/x509.c`) currently rejects non-P-256
keys and non-ECDSA signatures.

## Goals / Non-Goals

**Goals:**
- Verify RSA PKCS#1 v1.5 and P-384 ECDSA signatures.
- Parse and validate real-world certificate chains end to end.
- Populate the embedded root CA store.

**Non-Goals:**
- RSA key generation, encryption/decryption, or signing.
- Curves other than P-256 and P-384; EdDSA; client certificates.

## Decisions

### RSA verification via big-number modular exponentiation
RSA verification computes `s^e mod n`. Use the existing `bignumber` module for
modular exponentiation (square-and-multiply) with a generic modulus reduction.
Validate PKCS#1 v1.5 padding (EM = 0x00 || 0x01 || PS || 0x00 || DigestInfo)
and match the DigestInfo prefix against the expected hash.

### P-384 as a parallel to P-256
Reuse the EC point arithmetic structure from `ec_p256.c`, parameterised by the
P-384 field prime, group order, and curve constant `b`. Keep P-256 code intact;
add `ec_p384.c` and a P-384 point type (48-byte coordinates).

### X.509 parser extension
Store the parsed public key as a tagged union (P-256 EC / P-384 EC / RSA
modulus+exponent) and the signature algorithm as an enum extended with
sha256WithRSAEncryption, sha384WithRSAEncryption, sha512WithRSAEncryption, and
ecdsa-with-SHA384. The signature BIT STRING is interpreted as a DER
ECDSA-Sig-Value for ECDSA and a raw `s` for RSA.

### Root CA store
Add `certs/ca-bundle.pem` (public roots) and `scripts/generate-root-certs.c`
(a build-time host tool using stdio) that emits `src/crypto/tls_root_certs.c`.
The generated file is checked in so runtime builds need no tooling.

## Risks / Trade-offs

- [RSA exponentiation cost] → acceptable for handshake-frequency verification;
  bignumber already handles the widths.
- [P-384 duplicate code] → shared helpers minimise drift; P-256 stays untouched.
- [Root provenance/licensing] → use well-known public CA certificates.

## Open Questions

- Whether to also accept P-384 for the TLS handshake cipher suite is deferred;
  this change is limited to certificate verification.
