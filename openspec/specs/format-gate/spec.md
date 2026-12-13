# format-gate Specification

## Purpose

Defines the repository's clang-format tooling: which files the formatter may
touch, what the non-destructive check mode reports, and the exit status that
developers, agents and CI may rely on.

## Requirements

### Requirement: Formatting rewrites only tracked sources

The formatting entry point SHALL select its file list from the Git index
(tracked `.c` and `.h` files) and SHALL NOT touch untracked, ignored or
untracked-tree files, so running it can never mix unrelated or foreign
formatting into the working tree.

#### Scenario: Untracked source is left alone

- **WHEN** an untracked `.c` file with non-conforming formatting exists in the
  worktree and the formatting entry point runs
- **THEN** the untracked file SHALL remain byte-for-byte unchanged
- **AND** tracked files that need formatting SHALL be rewritten

#### Scenario: A foreign source tree is not walked

- **WHEN** an untracked directory containing `.c` and `.h` files exists inside
  the checkout (for example a vendored dependency or a build output tree)
- **THEN** the formatter SHALL NOT visit any file in that directory

#### Scenario: Formatting runs from any working directory

- **WHEN** the formatting entry point is invoked from a subdirectory of the
  checkout
- **THEN** it SHALL format the tracked files of the repository root
- **AND** it SHALL NOT depend on the caller's current working directory

### Requirement: Check mode is non-destructive and fails on unclean files

The check entry point SHALL run the formatter in dry-run mode over the same
tracked file list, SHALL name every file that needs formatting, and SHALL exit
non-zero when at least one file needs formatting. It SHALL NOT write to any
file.

#### Scenario: A file that needs formatting fails the check

- **WHEN** a tracked source is not clang-format clean and the check entry point
  runs
- **THEN** the check SHALL print that file's path
- **AND** it SHALL exit non-zero
- **AND** the file's bytes on disk SHALL be unchanged

#### Scenario: A clean tree passes the check

- **WHEN** every tracked `.c` and `.h` file matches the committed
  `.clang-format` style
- **THEN** the check SHALL exit 0
- **AND** it SHALL NOT report any file as needing formatting

#### Scenario: An empty file list is a failure

- **WHEN** the check entry point finds no tracked `.c` or `.h` files (for
  example it was run outside a Git checkout)
- **THEN** it SHALL exit non-zero with a diagnostic
- **AND** it SHALL NOT report success

### Requirement: Both platforms expose the same two entry points

The repository SHALL expose a formatting entry point and a check entry point on
Windows (`.bat`) and Linux/macOS (`.sh`), each with the same selection rules,
reporting and exit status.

#### Scenario: Windows and Linux report the same unclean set

- **WHEN** the check entry point runs on a tree that is not format-clean
- **THEN** both platforms SHALL report the same set of file paths
- **AND** both SHALL exit non-zero

#### Scenario: A missing formatter is reported, not ignored

- **WHEN** `clang-format` is not available on `PATH` and a check entry point
  runs
- **THEN** it SHALL exit non-zero with a diagnostic naming the missing tool

### Requirement: The tracked tree is format-clean

Every tracked `.c` and `.h` file SHALL be clean under the committed
`.clang-format` style, so the check entry point passes on a fresh checkout and
can be used as a gate.

#### Scenario: Fresh checkout passes the check

- **WHEN** the check entry point runs on the repository at the change that
  introduces this requirement
- **THEN** it SHALL exit 0
- **AND** it SHALL check every tracked `.c` and `.h` file rather than a subset

#### Scenario: Generated sources stay clean

- **WHEN** a tracked generated source is reformatted to satisfy the gate
- **THEN** the tool that generates it SHALL document that its output must be
  formatted before it is committed
