# build-script-hygiene Specification

## Purpose

Repository-wide rules that keep shell build scripts executable and
line-ending-correct on every checkout platform, and keep build artifacts out
of the working tree, so the documented `./build-linux-amd64.sh` and
`build-windows-amd64.bat` workflows behave the same for every developer.

## Requirements

### Requirement: Shell scripts use LF in the index and worktree

Every tracked `*.sh` file SHALL be stored in the Git index with LF endings and
checked out with LF endings, regardless of the developer's `core.autocrlf`
setting, so that a `#!/bin/bash` script is executable on Linux, WSL and Git
Bash from any checkout.

#### Scenario: Windows checkout runs a Linux build script

- **WHEN** a shell script is checked out on Windows with `core.autocrlf=true`
- **THEN** the worktree file SHALL contain LF line endings only
- **AND** `./build-linux-amd64.sh` under WSL or Git Bash SHALL run without
  `$'\r': command not found` errors

#### Scenario: Index and worktree agree after normalization

- **WHEN** `git ls-files --eol '*.sh'` is run after the policy is applied
- **THEN** every entry SHALL report `i/lf` and `w/lf`
- **AND** no entry SHALL report `w/crlf` or `w/mixed`

### Requirement: Batch scripts are checked out with CRLF

Every tracked `*.bat` file SHALL be checked out with CRLF endings so Windows
command scripts are not dependent on the developer's `core.autocrlf` setting.
The index SHALL keep the normalized LF form, as Git requires for text files.

#### Scenario: Batch script keeps CRLF

- **WHEN** a `*.bat` file is checked out on Linux or on Windows
- **THEN** the worktree file SHALL contain CRLF line endings
- **AND** the index SHALL store the same content with LF line endings

### Requirement: Every tracked shell script is executable

Every tracked `*.sh` file SHALL be recorded in the Git index with mode
`100755`, so the documented direct invocation works on a fresh Linux checkout
where the file mode comes from the index.

#### Scenario: Script modes after a fresh checkout

- **WHEN** `git ls-files -s '*.sh'` is run
- **THEN** every entry SHALL report mode `100755`
- **AND** no shell script SHALL be recorded as `100644`

#### Scenario: Demo validator is directly invokable

- **WHEN** a developer runs `../validate-demo.sh` from a demo directory on
  Linux
- **THEN** the script SHALL execute without a *Permission denied* error

### Requirement: Build artifacts are ignored completely

`.gitignore` SHALL ignore every file the demo and test build scripts create,
including extensionless Linux binaries, Windows `.exe` outputs, object files
and nested tool outputs, so a local build leaves no untracked files.

#### Scenario: Running a demo build leaves a clean status

- **WHEN** a demo's build script that exists for the current platform has been
  run
- **THEN** `git status --short` SHALL report no untracked files

#### Scenario: Named demo binaries are covered

- **WHEN** a demo writes a binary whose name is not `demo` (for example
  `github-fetch`, `bignumber-calc`, `pem-inspect`, `untar`, `gguf-probe`,
  `meta-probe` or `gzip-decompress`)
- **THEN** the binary SHALL be ignored on every platform where that demo has a
  build script
