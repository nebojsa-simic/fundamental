# Spec Delta

## Purpose

Defines how every commit merged into the fundamental library's `main` branch becomes its own SemVer GitHub tag and release, including branch-name version bumps, skip markers, failure handling, idempotent reruns, and the branch policy that keeps one pull request equal to one commit.

## ADDED Requirements

### Requirement: Every merged commit is released automatically
The release workflow SHALL build, verify and publish a GitHub Release for each commit that arrives on `main` through a pull request, one release per commit, in commit order. Runs SHALL be serialized so queued or merged commits are not lost, and each run SHALL process all releasable commits since the last release tag from oldest to newest.

#### Scenario: Single pull request merged
- **WHEN** a pull request is squash-merged into `main`
- **THEN** the workflow run triggered by that push creates exactly one tag and release for that commit

#### Scenario: Several unreleased commits
- **WHEN** a run starts and more than one releasable commit exists since the last tag
- **THEN** the workflow creates one release per commit, processed oldest to newest, each with its own version and notes

#### Scenario: Commit with skip marker
- **WHEN** a commit whose message contains `[skip release]` lands on `main`
- **THEN** no tag or release is created for that commit and it does not affect the version of later releases

### Requirement: Version bump follows the pull request branch name
The workflow SHALL determine the bump level of a commit from the head branch name of the pull request that produced it. A head branch starting with `major/` SHALL bump the major version, a branch starting with `feature/` SHALL bump the minor version, and any other branch prefix or a commit with no associated pull request SHALL bump the patch version.

#### Scenario: Feature branch
- **WHEN** the pull request head branch starts with `feature/`
- **THEN** the minor version is bumped

#### Scenario: Major branch
- **WHEN** the pull request head branch starts with `major/`
- **THEN** the major version is bumped

#### Scenario: Any other branch
- **WHEN** the pull request head branch has any other prefix such as `fix/`, `doc/`, `chore/`, an unrecognized name, or the commit has no associated pull request
- **THEN** the patch version is bumped

#### Scenario: First release with no existing tag
- **WHEN** no release tag exists yet
- **THEN** the base version is `0.0.0` and the bump rule is applied

#### Scenario: Existing latest tag is the base
- **WHEN** the latest release tag is `v0.3.0` and a `fix/*` pull request is merged
- **THEN** the next release version is `v0.3.1`

### Requirement: Version lives in the tag on the merged commit
The version SHALL be carried only by the git tag `vX.Y.Z`, which SHALL point directly at the merged commit whose tree was verified and packaged. The repository SHALL NOT require a committed version file, a release-bot version commit, a direct push to `main`, or a branch-protection bypass for a bot.

#### Scenario: Tag points at the merged commit
- **WHEN** release `vX.Y.Z` has been created
- **THEN** the commit tagged `vX.Y.Z` is the merged commit that produced the release and its tree matches the published archive

#### Scenario: No version commit is created
- **WHEN** a release is published for a commit on `main`
- **THEN** no additional release commit is pushed to `main` and the tag is never force-pushed or moved

### Requirement: Failed runs can be re-run safely
The release workflow SHALL be idempotent so that a re-run completes an interrupted release instead of creating another tag or version.

#### Scenario: Re-run after partial failure
- **WHEN** the workflow is re-run after it failed after the tag was created but before the release was published
- **THEN** the release for the existing tag is published and no additional tag is created

#### Scenario: Already-tagged commit is skipped
- **WHEN** a later run lists commits since the last tag and a commit already has a release tag
- **THEN** that commit is not tagged or released again

### Requirement: A commit that cannot be verified is skipped
A commit whose verification fails SHALL NOT be tagged or released. The run SHALL continue with the following commits and finish as failed, naming the commits that were not released.

#### Scenario: Broken commit in the middle
- **WHEN** commits A, B and C are unreleased and B fails its verification
- **THEN** A and C are released, B is not, and the run is reported as failed naming B

#### Scenario: Skipped commit is never released late
- **WHEN** a later commit has already been released
- **THEN** an earlier skipped commit is not released on its own, so release versions stay in commit order and the latest release points at the newest released commit

#### Scenario: Retry before anything newer is released
- **WHEN** the workflow is re-run after a failure caused by the build environment and no later commit has been released
- **THEN** the commit is attempted again

### Requirement: Main accepts changes only through squash-merged pull requests
The `main` branch SHALL be configured to require pull requests with the verification check passing, and merge commits and rebase merges SHALL be disabled so that one pull request adds exactly one commit to `main`.

#### Scenario: Direct push rejected
- **WHEN** a maintainer pushes to `main` directly
- **THEN** the push is rejected by branch protection

#### Scenario: Squash only
- **WHEN** a pull request is merged
- **THEN** exactly one commit is added to `main`
