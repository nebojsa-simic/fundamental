# pem-inspect Specification

## Purpose

The `pem-inspect` demo reads a PEM bundle, parses each X.509 certificate
with the crypto module and prints a human-readable summary on Windows and
Linux.

## Requirements

### Requirement: Certificate inspection output

When given a readable, non-empty PEM bundle whose PEM framing parses, the
demo SHALL print a summary for each parseable certificate and exit with
status 0. Bundles beyond the demo's fixed limits (more than 4 MiB, or more
than 128 certificate blocks) are rejected with a limit error and a non-zero
status instead.

#### Scenario: PEM bundle with certificates

- **WHEN** the demo is executed with a path to a PEM file whose blocks parse
  successfully
- **THEN** it prints the file path and byte size, the certificate count, and
  for each certificate its index out of the total, subject and issuer common
  names, validity start and end, CA/path-length status, SAN DNS names, public
  key type, signature algorithm, DER size and SHA-256 fingerprint, then
  `Done.`, and exits with status 0

#### Scenario: Unparseable certificate block

- **WHEN** a block in the bundle fails X.509 parsing
- **THEN** the demo prints that block's index and parse error code, continues
  with the remaining blocks, and still exits with status 0

#### Scenario: Default file

- **WHEN** the demo is executed with no arguments from a directory
  containing `sample.pem`
- **THEN** it inspects `sample.pem` as if that path had been passed

#### Scenario: Bundle exceeds demo limits

- **WHEN** the file is larger than 4 MiB or contains more than 128
  certificate blocks
- **THEN** the demo prints a limit error and exits with a non-zero status

### Requirement: Inspection error handling

The demo SHALL report a diagnostic and exit with a non-zero status when the
input cannot be inspected at all.

#### Scenario: Missing or unreadable file

- **WHEN** the demo is executed with a path that does not exist or cannot be
  read
- **THEN** it prints an error and exits with a non-zero status

#### Scenario: Empty file

- **WHEN** the file is readable but zero bytes long
- **THEN** the demo prints `File is empty` and exits with a non-zero status

#### Scenario: No certificate blocks

- **WHEN** the file is readable, non-empty and contains no
  `BEGIN CERTIFICATE` block
- **THEN** the demo prints `No 'BEGIN CERTIFICATE' blocks found` and exits
  with a non-zero status

#### Scenario: Malformed PEM framing

- **WHEN** the file is readable but a certificate block's base64 body or its
  `BEGIN`/`END` pairing is invalid
- **THEN** the demo reports that PEM parsing failed and exits with a non-zero
  status

### Requirement: Reported algorithm coverage

The demo SHALL report public key type and signature algorithm only for the
subset it identifies, and SHALL label anything else `unsupported` or
`unknown` rather than guessing.

#### Scenario: Certificate outside the identified subset

- **WHEN** a certificate parses but is not EC P-256 with an
  ecdsa-with-SHA256 signature
- **THEN** the demo prints `unsupported` for the public key or `unknown` for
  the signature instead of a specific algorithm name

### Requirement: Cross-platform build

The demo SHALL build from its per-platform build script on Windows and Linux,
and each script's source list SHALL include every crypto unit the parser
needs: `sha256.c`, `sha384.c`, `ec_p256.c`, `ec_p384.c`, `rsa.c`, `x509.c`
and `pem.c`.

#### Scenario: Windows build

- **WHEN** `build-windows-amd64.bat` is executed in `demos/pem-inspect/`
- **THEN** compilation and linking succeed with no undefined references, the
  script exits with status 0, and `pem-inspect.exe` is produced

#### Scenario: Linux build

- **WHEN** `build-linux-amd64.sh` is executed in `demos/pem-inspect/`
- **THEN** compilation and linking succeed, the script exits with status 0,
  and `pem-inspect` is produced

#### Scenario: Source lists are complete

- **WHEN** either build script's source list is inspected
- **THEN** it names all seven crypto units required by the parser, so a
  parser change cannot leave one platform without a unit the other has

### Requirement: Demo build documentation

`demos/README.md` SHALL list the modules the demo actually uses and a working
build-and-run command for each supported platform.

#### Scenario: Documented commands

- **WHEN** a reader follows the `pem-inspect` row of `demos/README.md` on
  Windows or Linux
- **THEN** the documented command matches the script and binary names in
  `demos/pem-inspect/`, and the module list names crypto (PEM, X.509,
  SHA-256/384, EC P-256/P-384, RSA), file I/O, filesystem and console
