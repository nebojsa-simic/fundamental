# Spec Delta

## Purpose

Defines the verification gate that runs on pull requests and before any release is tagged or published, the native runner toolchain assumptions, and the release archive validation that must pass before assets are attached.

## ADDED Requirements

### Requirement: Full verification matrix gates releases
The release workflow SHALL run the shared verification matrix on native Windows and Linux runners before creating a tag or publishing anything. Both platforms SHALL run their test runner, both test-source policy gates (normal and parity mode) and their demo runner; Linux SHALL also run the build-script check and the format check. A failure in any check SHALL prevent the tag and release for that commit.

#### Scenario: All checks pass
- **WHEN** the Windows and Linux test runners, both policy gates in normal and parity mode, the Linux build-script and format checks, and both demo runners all pass for a commit
- **THEN** the matrix and aggregate verification check succeed and the workflow proceeds to package and publish the release for that commit

#### Scenario: Any check fails
- **WHEN** any verification step fails for a commit
- **THEN** the aggregate verification check fails and no tag or release is created for that commit

### Requirement: Pull requests run the same verification matrix
The verification workflow SHALL run the same per-platform verification matrix on pull requests targeting `main` and report its status on the pull request so breakage is caught before merge. Pull requests targeting other branches SHALL NOT trigger the workflow.

#### Scenario: Pull request opened or updated
- **WHEN** a pull request targeting `main` is opened or updated
- **THEN** the Windows job runs its tests, both policy gates (normal and parity) and demos, the Linux job runs the same plus the build-script and format checks, and both report their status on the pull request

#### Scenario: Pull request targets another branch
- **WHEN** a pull request targets a branch other than `main`
- **THEN** the verification workflow is not triggered

### Requirement: Verification workflow is callable for a specific commit
The verification workflow SHALL be callable via `workflow_call` with an optional `ref` string input defaulting to empty. A provided `ref` SHALL be checked out and verified so a caller such as the release workflow can verify a specific candidate commit's tree; an empty or omitted `ref` SHALL verify the caller's event ref/SHA.

#### Scenario: Called with an explicit ref
- **WHEN** the workflow is called with a non-empty `ref` input
- **THEN** all verification jobs check out and verify that ref's tree

#### Scenario: Called without a ref
- **WHEN** the workflow is called with an empty or omitted `ref` input
- **THEN** all verification jobs verify the caller's event ref/SHA

### Requirement: Aggregate verification check requires all verification jobs
The verification workflow SHALL expose a single aggregate job named `verify` that depends on the Windows and Linux verification jobs (and, once added by a later slice, any additional verification job such as packaging). The aggregate job SHALL succeed only when every job it depends on has result `success`; otherwise `verify` SHALL not succeed. The aggregate job SHALL be the single required status check name for branch protection.

#### Scenario: All verification jobs succeed
- **WHEN** both the Windows and Linux verification jobs complete with success
- **THEN** the aggregate `verify` check succeeds and the pull request shows that single required check passing

#### Scenario: A platform job fails
- **WHEN** either the Windows or Linux verification job fails
- **THEN** the aggregate `verify` check does not succeed

#### Scenario: A platform job is cancelled or skipped
- **WHEN** either platform job is cancelled or skipped so it does not succeed
- **THEN** the aggregate `verify` check does not succeed

#### Scenario: A later verification job is added to the aggregate
- **WHEN** a later slice (packaging) adds a job to the workflow and includes it in `verify`'s dependencies and that job fails
- **THEN** the aggregate `verify` check does not succeed

#### Scenario: Whole workflow run is cancelled
- **WHEN** the workflow run is cancelled so the aggregate job is cancelled as well
- **THEN** the `verify` check reports cancelled and does not satisfy the required check

### Requirement: Verification runs with pinned native toolchains
Verification SHALL run on native platform runners (`windows-latest`, `ubuntu-latest`) with pinned toolchains: PowerShell 7.7.1 and winlibs MinGW GCC 16.2.0 r3 on Windows, and `clang-format` 22.1.8 on Linux. Each platform job SHALL log its provisioned tool versions and the Linux job SHALL verify `clang-format --version` reports 22.1.8. The format check SHALL fail when the formatter is unavailable or a tracked C source is not clean under the pinned formatter.

#### Scenario: Formatter unavailable or source unformatted
- **WHEN** `clang-format` is unavailable, provisioning fails, or a tracked C source is not clean under the pinned 22.1.8 formatter
- **THEN** the format check fails and the Linux verification job does not succeed

#### Scenario: Formatter version mismatch
- **WHEN** the resolved `clang-format --version` does not report 22.1.8
- **THEN** the Linux job fails its version assertion instead of linting with a different formatter version

#### Scenario: Windows toolchain is provisioned
- **WHEN** the Windows verification job runs
- **THEN** it uses the provisioned pinned PowerShell 7.7.1 and winlibs MinGW GCC 16.2.0 r3 ahead of preinstalled tools, logs their versions, and executes the repository Windows scripts

#### Scenario: Linux toolchain is provisioned
- **WHEN** the Linux verification job runs
- **THEN** it resolves the provisioned pinned `clang-format` 22.1.8 ahead of preinstalled tools, asserts and logs its version, and logs the other tool versions

### Requirement: Release archive is validated before publishing
Before a tag or release is published, the workflow SHALL validate the packaged archive: its top-level directory SHALL match `fundamental-vX.Y.Z`, it SHALL contain the selected source trees and files, it SHALL exclude tests, demos, tools, models, scripts and certs, extracted file content and executable modes SHALL match the released commit tree, and the `.sha256` asset SHALL match the archive bytes.

#### Scenario: Archive matches the released commit
- **WHEN** the archive is validated for release `vX.Y.Z`
- **THEN** its top-level directory is `fundamental-vX.Y.Z`, the required files are present, excluded directories are absent, and extracted content matches the released commit tree

#### Scenario: Invalid archive blocks release
- **WHEN** archive validation detects a missing required path, a forbidden path, a content or mode mismatch, or a checksum mismatch
- **THEN** no tag or release is created and the run fails
