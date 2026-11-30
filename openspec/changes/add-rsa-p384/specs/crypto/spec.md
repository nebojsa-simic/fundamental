# Spec Delta

## ADDED Requirements

### Requirement: RSA PKCS#1 v1.5 signature verification
The system SHALL verify RSA PKCS#1 v1.5 signatures over SHA-256, SHA-384, and
SHA-512 digests using an RSA public key expressed as a modulus and public
exponent. Verification SHALL return zero for a valid signature and non-zero
for an invalid or malformed signature.

#### Scenario: Valid RSA-SHA256 signature
- **WHEN** an RSA-SHA256 signature over a known message is verified with the
  matching public key
- **THEN** verification returns zero

#### Scenario: Tampered RSA signature
- **WHEN** one byte of the signature is altered
- **THEN** verification returns non-zero

#### Scenario: Mismatched hash algorithm
- **WHEN** a signature is verified using a different hash algorithm than the
  one used to sign
- **THEN** verification returns non-zero

### Requirement: NIST P-384 ECDSA signature verification
The system SHALL implement point arithmetic and ECDSA verification on NIST
P-384 (secp384r1) and verify ecdsa-with-SHA384 signatures.

#### Scenario: Valid P-384 ECDSA signature
- **WHEN** an ecdsa-with-SHA384 signature over a known message is verified
  with the matching P-384 public key
- **THEN** verification returns zero

#### Scenario: Invalid P-384 public key
- **WHEN** a P-384 public key not on the curve is used
- **THEN** verification returns non-zero

### Requirement: X.509 RSA and P-384 key support
The system SHALL extend the X.509 parser to accept RSA public keys
(rsaEncryption OID) and P-384 EC public keys (secp384r1), and to recognise
sha256WithRSAEncryption, sha384WithRSAEncryption, sha512WithRSAEncryption, and
ecdsa-with-SHA384 signature algorithms.

#### Scenario: Parse an RSA-signed certificate
- **WHEN** a certificate signed with sha256WithRSAEncryption is parsed
- **THEN** the parse succeeds and the RSA public key and signature are exposed

#### Scenario: Parse a P-384 leaf certificate
- **WHEN** a certificate carrying a P-384 public key signed with
  ecdsa-with-SHA384 is parsed
- **THEN** the parse succeeds and the P-384 public key is exposed

### Requirement: Chain validation for RSA and P-384
The system SHALL verify certificate chains whose signatures use RSA or P-384
ECDSA, walking from the leaf to a trusted root in the provided bundle.

#### Scenario: RSA chain validates
- **WHEN** an RSA-signed leaf chains to a trusted RSA root
- **THEN** chain validation returns zero

#### Scenario: Mixed P-384 ECDSA and RSA chain validates
- **WHEN** a P-384 ECDSA-signed leaf chains through a P-384 intermediate to an
  RSA root
- **THEN** chain validation returns zero

### Requirement: Embedded root CA store population
The system SHALL ship a generated `src/crypto/tls_root_certs.c` containing at
least ten common public root certificates usable for validating real HTTPS
chains.

#### Scenario: Generated roots are present
- **WHEN** the source tree is built
- **THEN** `src/crypto/tls_root_certs.c` is present and non-empty

#### Scenario: A public root parses
- **WHEN** the embedded roots are parsed by the X.509 parser
- **THEN** each root parses successfully
