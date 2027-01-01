# Spec Delta

## Purpose

Defines how each release's notes are generated from the pull request that produced the released commit, including the breaking-changes callout and the rule that a release becomes visible only after its assets are attached.

## ADDED Requirements

### Requirement: Release notes are generated from the merged pull request
Each release's notes SHALL be generated from the pull request that produced the released commit, with no manual editing. The notes SHALL contain that pull request's title, number and link and SHALL NOT list unrelated commits or release-bot commits.

#### Scenario: Notes contain the producing pull request
- **WHEN** a release is created for a commit produced by squash-merging a pull request
- **THEN** the release notes contain that pull request's title, number and link

#### Scenario: No unrelated changes listed
- **WHEN** release notes are generated
- **THEN** they list only the pull request for the released commit and no earlier or later commits

### Requirement: Breaking changes are highlighted
When the released commit comes from a pull request whose head branch starts with `major/`, the release notes SHALL contain a "Breaking changes" section that names that pull request. Notes for any other branch SHALL NOT contain a "Breaking changes" section.

#### Scenario: Major branch
- **WHEN** the released commit comes from a pull request whose head branch starts with `major/`
- **THEN** the release notes contain a "Breaking changes" section naming the pull request

#### Scenario: Non-major branch
- **WHEN** the released commit comes from any other branch
- **THEN** the release notes contain no "Breaking changes" section

### Requirement: Release becomes visible only when complete
A release SHALL remain a draft until the archive and checksum assets have been attached, and SHALL become published only after all assets and generated notes are present.

#### Scenario: Assets are still uploading
- **WHEN** the archive or checksum asset has not yet been attached to the release
- **THEN** the release remains a draft and is not visible as the latest published release

#### Scenario: Release is complete
- **WHEN** both assets and generated notes are attached
- **THEN** the release is published
