# Spec Delta

## Purpose

Defines the user-facing README guidance for downloading and verifying release archives, using the library through `fundamental-cli` or manual vendoring, and the maintainer runbook for operating the automated release process.

## ADDED Requirements

### Requirement: README documents release archive downloads
The README SHALL provide copyable commands that download `fundamental-src.tar.gz` and `fundamental-src.tar.gz.sha256` from the latest release and from a pinned tag, on Windows and Linux, and extract the archive.

#### Scenario: Download latest release on Linux
- **WHEN** the user runs the Linux README commands in a directory of their choice
- **THEN** `curl -fL https://github.com/nebojsa-simic/fundamental/releases/latest/download/fundamental-src.tar.gz -o fundamental-src.tar.gz`, the matching `.sha256` download and `tar -xzf fundamental-src.tar.gz` produce the extracted `fundamental-vX.Y.Z/` tree

#### Scenario: Pinned version documented
- **WHEN** the user wants a specific release
- **THEN** the README shows the tagged URL form `releases/download/vX.Y.Z/fundamental-src.tar.gz` and its `.sha256` companion

### Requirement: README documents checksum verification
The README SHALL show how to verify the downloaded archive against its `.sha256` asset on Linux, using `sha256sum -c`, and on Windows, using PowerShell `Get-FileHash`.

#### Scenario: Optional verification on Linux
- **WHEN** the user follows the Linux verification instructions
- **THEN** the documented command compares the archive digest with `fundamental-src.tar.gz.sha256`

#### Scenario: Optional verification on Windows
- **WHEN** the user follows the Windows verification instructions
- **THEN** the documented PowerShell command compares the archive SHA-256 digest with the released `.sha256` asset

### Requirement: README documents consumption through fundamental-cli and manual vendoring
The README SHALL describe `fun init` and `fun update` as the consumer path that downloads the release archive, and SHALL describe how to vendor the extracted `arch/`, `include/`, `src/` and `.opencode/skills/` directories manually into `vendor/fundamental/`.

#### Scenario: Consumer path uses fun commands
- **WHEN** the README is rendered
- **THEN** it shows `fun init` and `fun update` as the primary way to obtain and update fundamental in a project

#### Scenario: Manual vendoring documented
- **WHEN** a user wants to vendor without fundamental-cli
- **THEN** the README instructs copying the extracted `arch/`, `include/`, `src/` and `.opencode/skills/` directories into `vendor/fundamental/`

### Requirement: Coding agents get copyable instructions
The README SHALL contain a copyable plain-text block addressed to coding agents that tells them how to download the latest release archive, verify its checksum, vendor the required directories, and use the library in a project.

#### Scenario: Agent follows the block on a fresh machine
- **WHEN** the block is given to a coding agent on a fresh machine
- **THEN** it contains everything needed to download `fundamental-src.tar.gz`, verify it against `fundamental-src.tar.gz.sha256`, extract the archive and vendor the source trees

#### Scenario: Block is copyable
- **WHEN** the README is rendered
- **THEN** the agent block is a single fenced code block that can be copied without including README prose

### Requirement: Maintainer release runbook exists
The repository SHALL include `docs/release.md` covering how releases are triggered, the pull request branch naming rules, what the workflow tags and publishes, the post-release verification checklist, rollback and renumbering, skipping a release with `[skip release]`, and recovery of failed runs.

#### Scenario: Runbook covers operation and recovery
- **WHEN** a maintainer reads `docs/release.md`
- **THEN** it documents triggers, branch naming, verification, rollback, skipping and failed-run recovery

#### Scenario: Runbook covers first-release migration
- **WHEN** the first automated release runs with existing tags present
- **THEN** the runbook documents how existing tags and any unreleased commits on `main` are handled
