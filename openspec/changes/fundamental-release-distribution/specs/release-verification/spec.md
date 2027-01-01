# Spec Delta

## Purpose

Defines the verification gate that runs on pull requests and before any release is tagged or published, the native runner toolchain assumptions, and the release archive validation that must pass before assets are attached.

## ADDED Requirements

### Requirement: Full verification matrix gates releases
The release workflow SHALL run the full verification matrix on native Windows and Linux runners before creating a tag or publishing anything: both test runners, the test-source policy gates, the build-script check, the format check and the demo runner. A failure in any check SHALL prevent the tag and release for that commit.

#### Scenario: All checks pass
- **WHEN** the Windows and Linux test runners, policy gates, build-script check, format check and demo runner all pass for a commit
- **THEN** the workflow proceeds to package and publish the release for that commit

#### Scenario: Any check fails
- **WHEN** any verification step fails for a commit
- **THEN** no tag or release is created for that commit

### Requirement: Pull requests run the same verification matrix
The same verification matrix SHALL run on pull requests targeting `main` and report its status on the pull request so breakage is caught before merge.

#### Scenario: Pull request opened or updated
- **WHEN** a pull request targeting `main` is opened or updated
- **THEN** the Windows and Linux verification jobs run and report their status on the pull request

### Requirement: Verification runs with pinned native toolchains
Verification SHALL run on native platform runners with the required tools provisioned and pinned: Windows PowerShell 7 and MinGW GCC, and `clang-format` version 22.1.8 for the format gate. The format check SHALL fail when the formatter is missing or a tracked C source differs from the committed style.

#### Scenario: Missing or mismatched formatter
- **WHEN** `clang-format` is unavailable or a tracked C source is not formatted with version 22.1.8
- **THEN** the format check fails and the verification job fails

#### Scenario: Windows toolchain is provisioned
- **WHEN** the Windows verification job runs
- **THEN** it uses PowerShell 7 and MinGW GCC from the pinned provisioning step and executes the repository Windows scripts

### Requirement: Release archive is validated before publishing
Before a tag or release is published, the workflow SHALL validate the packaged archive: its top-level directory SHALL match `fundamental-vX.Y.Z`, it SHALL contain the selected source trees and files, it SHALL exclude tests, demos, tools, models, scripts and certs, extracted file content and executable modes SHALL match the released commit tree, and the `.sha256` asset SHALL match the archive bytes.

#### Scenario: Archive matches the released commit
- **WHEN** the archive is validated for release `vX.Y.Z`
- **THEN** its top-level directory is `fundamental-vX.Y.Z`, the required files are present, excluded directories are absent, and extracted content matches the released commit tree

#### Scenario: Invalid archive blocks release
- **WHEN** archive validation detects a missing required path, a forbidden path, a content or mode mismatch, or a checksum mismatch
- **THEN** no tag or release is created and the run fails
