# Spec Delta

## Purpose

Defines the published source archive: its stable asset names and download URLs, the fixed top-level folder and selected contents, and the mandatory SHA-256 companion asset.

## ADDED Requirements

### Requirement: Release publishes a named source archive and checksum
Each release SHALL attach exactly two assets: `fundamental-src.tar.gz` and `fundamental-src.tar.gz.sha256`. The `.sha256` asset SHALL contain the lowercase 64-hexadecimal SHA-256 digest of `fundamental-src.tar.gz` followed by two spaces, the archive file name and a newline so that `sha256sum -c fundamental-src.tar.gz.sha256` succeeds.

#### Scenario: Assets attached to a release
- **WHEN** release `vX.Y.Z` is published
- **THEN** it contains `fundamental-src.tar.gz` and `fundamental-src.tar.gz.sha256`

#### Scenario: Checksum format verifies
- **WHEN** a user downloads both assets and runs `sha256sum -c fundamental-src.tar.gz.sha256`
- **THEN** the check succeeds for `fundamental-src.tar.gz`

#### Scenario: Checksum mismatch detected
- **WHEN** the archive bytes differ from the digest in the `.sha256` asset
- **THEN** checksum verification fails

### Requirement: Archive has a versioned top-level directory and fixed contents
The archive SHALL contain a single top-level directory `fundamental-vX.Y.Z/` matching the release tag, containing `arch/`, `include/`, `src/`, `.opencode/skills/`, `README.md` and `LICENSE`. It SHALL exclude `tests/`, `demos/`, `tools/`, `models/`, `scripts/` and `certs/`. File paths, executable modes and line-ending bytes SHALL match the released commit tree.

#### Scenario: Archive layout is correct
- **WHEN** `fundamental-src.tar.gz` from release `vX.Y.Z` is extracted
- **THEN** it produces `fundamental-vX.Y.Z/` with `arch/`, `include/`, `src/`, `.opencode/skills/`, `README.md` and `LICENSE`

#### Scenario: Development-only directories are excluded
- **WHEN** the archive contents are listed
- **THEN** no entry under `tests/`, `demos/`, `tools/`, `models/`, `scripts/` or `certs/` is present

#### Scenario: Archived sources preserve executable modes and bytes
- **WHEN** files from the archive are compared with the released commit tree
- **THEN** relative paths, file contents including LF line endings, and executable modes match

### Requirement: Version is carried by the archive directory and tag
The release archive SHALL NOT require a committed `VERSION` file or embedded version file; the version SHALL be observable from the release tag and the archive top-level directory `fundamental-vX.Y.Z/`.

#### Scenario: Archive top-level directory matches the tag
- **WHEN** the archive attached to tag `vX.Y.Z` is inspected
- **THEN** its single top-level directory is named `fundamental-vX.Y.Z`

### Requirement: Assets have stable latest and pinned download URLs
The fixed asset names SHALL allow downloading the newest release through `https://github.com/nebojsa-simic/fundamental/releases/latest/download/fundamental-src.tar.gz` and its checksum through the matching `.sha256` path, and a specific release through `https://github.com/nebojsa-simic/fundamental/releases/download/vX.Y.Z/fundamental-src.tar.gz` and its matching `.sha256` path.

#### Scenario: Download latest release asset
- **WHEN** a user requests `https://github.com/nebojsa-simic/fundamental/releases/latest/download/fundamental-src.tar.gz`
- **THEN** the download resolves to the archive of the newest published release

#### Scenario: Download pinned release asset
- **WHEN** a user requests `https://github.com/nebojsa-simic/fundamental/releases/download/vX.Y.Z/fundamental-src.tar.gz`
- **THEN** the download resolves to the archive of release `vX.Y.Z`
