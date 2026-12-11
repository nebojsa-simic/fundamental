# Spec Delta

## ADDED Requirements

### Requirement: P-384 ECDSA verification time bound

A full ECDSA signature verification on NIST P-384 SHALL complete in under 100
milliseconds when the library is compiled with `-Os`, and in under 2 seconds
when compiled with `-O0`, as asserted by a timing check in the crypto test
suite on the machine running it. The check measures the best (minimum) of
several timed verifications to filter scheduler/clock noise, using the same
bound. Verification results SHALL
be identical to the existing implementation.

#### Scenario: P-384 verification meets the time bound

- **WHEN** the crypto test suite performs repeated ECDSA P-384 signature
  verifications and takes the minimum per-verification time across the samples
- **THEN** the verification succeeds and the minimum completes within the bound
  for the active optimization level

### Requirement: Trust anchor identity match skips signature verification

During certificate chain validation, when the last certificate served by the
peer has a subject and SubjectPublicKeyInfo that exactly match a bundled
trusted root, the chain SHALL be accepted without signature-verifying that
certificate against the bundle. This identity shortcut SHALL apply only when
the chain contains at least two certificates, so a lone self-signed
certificate still has to verify against the bundle. When the last served
certificate does not match any bundled root by identity, the chain SHALL be
validated by signature-verifying that certificate against a bundled root with
a matching issuer name, as before.

#### Scenario: Peer serves the root certificate in the chain

- **WHEN** a server presents a chain whose last certificate matches a bundled
  trust anchor in subject and SubjectPublicKeyInfo bytes
- **THEN** validation succeeds and no signature verification of the anchor is
  performed

#### Scenario: Single-certificate chain is not trusted by identity

- **WHEN** a chain contains only one certificate that copies a bundled root's
  subject and SubjectPublicKeyInfo but does not carry a valid signature
- **THEN** validation rejects it instead of accepting it on identity alone

#### Scenario: Peer does not serve the root certificate

- **WHEN** a server presents a chain whose last certificate is an intermediate
  not present in the bundle
- **THEN** the intermediate is signature-verified against a bundled root with
  a matching issuer name and the chain is accepted or rejected as before
