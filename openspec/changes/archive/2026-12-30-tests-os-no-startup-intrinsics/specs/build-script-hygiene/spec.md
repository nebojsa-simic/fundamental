# Spec Delta: build-script-hygiene

## MODIFIED Requirements

### Requirement: Test build scripts build freestanding binaries

Every test build script with a compiler invocation SHALL stay within the policy
gate's bounded build-script grammar and build freestanding binaries according
to the canonical rules in the scenarios below, including the canonical `-Os`
optimization flag and the `-fno-builtin` and
`-fno-tree-loop-distribute-patterns` codegen flags on every compiler
invocation; scripts with no compiler invocation and no unsupported
assignment/construct are no-op placeholders.

#### Scenario: Windows build scripts link freestanding

- **WHEN** a Windows test build script links any executable, including helpers
  and math variants
- **THEN** each compiler invocation includes `-ffreestanding`, `-Os`,
  `-fno-builtin` and `-fno-tree-loop-distribute-patterns` and each linking
  invocation includes `-nostdlib`, `-Wl,--subsystem,console` and
  `arch/startup/windows-amd64/windows.c`
- **AND** its `-l*` flags are limited to the allowed OS import libraries:
  `kernel32`, `advapi32`, `ws2_32` and `mswsock`

#### Scenario: Linux build scripts link freestanding

- **WHEN** a Linux test build script links any executable, including helpers
  and math variants
- **THEN** each compiler invocation includes `-ffreestanding`, `-Os`,
  `-fno-builtin` and `-fno-tree-loop-distribute-patterns` and each linking
  invocation includes `-nostdlib`,
  `arch/startup/linux-amd64/linux.c` and `arch/config/linux-amd64/env.c`
- **AND** it contains no `-pthread` and no `-l*` library flags

#### Scenario: Missing codegen flags are rejected

- **WHEN** any compiler invocation, including an object-only `-c` compile or a
  helper link, omits `-fno-builtin` or `-fno-tree-loop-distribute-patterns`
- **THEN** the policy gate reports the normalized script path and the distinct
  `build-missing-no-builtin` or
  `build-missing-no-tree-loop-distribute-patterns` rule respectively and exits
  non-zero

#### Scenario: Forbidden flags and unlisted import libraries are excluded

- **WHEN** a compiler invocation contains any of `-pthread`,
  `-static-libgcc`, `-shared-libgcc`, `-mwindows`, `-Wl,--subsystem,windows`,
  `-fbuiltin`, `-ftree-loop-distribute-patterns`, any Linux `-l*` flag, or a
  Windows `-l*` library outside `kernel32`, `advapi32`, `ws2_32`, `mswsock`
  (for example `-lmsvcrt` or `-luser32`)
- **THEN** the invocation violates the canonical test build-script rules

#### Scenario: Positive synthesis flags are rejected

- **WHEN** a compiler invocation contains `-fbuiltin` or
  `-ftree-loop-distribute-patterns`, including when the matching
  `-fno-builtin`/`-fno-tree-loop-distribute-patterns` flag is also present and
  regardless of their order
- **THEN** the policy gate reports the normalized script path and
  `build-forbidden-flag` and exits non-zero

#### Scenario: Batch inline caret escapes are rejected script-wide

- **WHEN** any line of a Windows batch build script (including inert commands,
  assignments, `REM`/`::` comment lines and compiler invocations) contains an
  unquoted inline `^` other than a trailing line-continuation caret that is the
  final character of the line with no trailing spaces/tabs, such as
  `-f^builtin`, `-ftree-loop-distribute-^patterns`, `echo hello^world`, a
  quoted-caret scalar expanded unquoted, a caret followed by trailing
  spaces/tabs, or a `REM` line ending in `^`
- **THEN** the policy gate reports the normalized script path and
  `build-unsupported-construct` and exits non-zero
- **AND** quoted literal `^` characters remain accepted and a trailing caret
  inside an open quote is not treated as continuation
- **AND** a `REM` line's trailing `^` is never joined onto the next line; the
  next physical line is audited as its own command

#### Scenario: GCC response-file tokens are rejected

- **WHEN** a shell or batch compiler invocation contains any token starting
  with `@`, such as `@flags.rsp`, including on helper or `-c` invocations
- **THEN** the policy gate reports the normalized script path and
  `build-unsupported-construct` and exits non-zero

#### Scenario: Batch scalar quote/caret values and multi-token command words are rejected

- **WHEN** a batch scalar assignment value contains `^` or `"`, an expansion
  leaves unbalanced quote state, or a batch command word expands to more than
  one token (for example `set CC=gcc -fno-builtin` followed by `%CC% ...`)
- **THEN** the policy gate reports the normalized script path and
  `build-unsupported-construct` and exits non-zero

#### Scenario: Shell brace expansion is rejected

- **WHEN** a shell build script contains an unquoted `{` or `}` outside a
  `${...}` parameter expansion, such as `{@,@}flags.rsp` or
  `{-fbuiltin,test.c}`
- **THEN** the policy gate reports the normalized script path and
  `build-unsupported-construct` and exits non-zero

#### Scenario: Every command line is validated for unsupported syntax

- **WHEN** any shell or batch command line, including inert or non-compiler
  commands, contains an unsupported unquoted single `&`/`|`, redirection
  `>`/`<` outside the confined heredoc form, grouping parentheses outside
  supported shell array/canonical assignment forms or batch inert `if` block
  forms, an extra leading `@` echo prefix such as `@@gcc`, or a command-executing
  wrapper prefix such as `call`, `eval`, `source`, `.` or `exec`
- **THEN** the policy gate reports the normalized script path and
  `build-unsupported-construct` and exits non-zero instead of skipping the line
  or wrapper tail

#### Scenario: Shell assignment-prefixed commands and IFS assignments are rejected

- **WHEN** a shell assignment's RHS is followed by unquoted whitespace and a
  command tail (for example `A=1 $C ...`, `CFLAGS=-O2 $CC ... -fbuiltin` or
  `CFLAGS=-O2 cc ... @flags.rsp`), or a shell assignment assigns `IFS`
  (for example `IFS=,`)
- **THEN** the policy gate reports the normalized script path and
  `build-unsupported-construct` and exits non-zero instead of treating the line
  as a pure scalar assignment

#### Scenario: Shell array expansion and reassignment are strict

- **WHEN** a shell script expands an array unquoted (`${ARR[@]}` or
  `${ARR[*]}`) instead of `"${ARR[@]}"`/`"${ARR[*]}"`, or reassigns a name
  previously assigned as an array to a scalar (`X=(a b)` then `X=plain`)
- **THEN** the policy gate reports the normalized script path and
  `build-unsupported-construct` and exits non-zero
- **AND** quoted array expansion `"${ARR[@]}"`/`"${ARR[*]}"` remains accepted

#### Scenario: Batch single-line if tails and REM lines are restricted

- **WHEN** a batch single-line `if` command tail is not a literal safe form
  (block opener `if ... (`, literal `echo` or literal `exit /b <N>`), for
  example a variable-expanded or compiler tail such as `if 1==1 %C% ...` or
  `if exist test.c %CC% ... @flags.rsp`, or a `REM` line contains an unquoted
  inline caret
- **THEN** the policy gate reports the normalized script path and
  `build-unsupported-construct` and exits non-zero
- **AND** allowed block opener and literal safe tails remain accepted and lines
  after a `REM` line are audited independently

#### Scenario: Missing or non-canonical optimization flag is rejected

- **WHEN** any compiler invocation, including an object-only compile or a
  helper link, omits `-Os`, uses another optimization flag such as `-O0`,
  `-O2` or `-Og`, or carries more than one optimization flag
- **THEN** the policy gate reports the normalized script path and
  `build-missing-os` and exits non-zero

#### Scenario: Helper invocations are freestanding

- **WHEN** a suite script builds helper executables such as the process argv
  children or the three `path_type` executables
- **THEN** every helper compiler/link invocation carries the same freestanding
  flags, `-Os`, `-fno-builtin`, `-fno-tree-loop-distribute-patterns`, startup
  source, env source on Linux and allowed linkage as the suite binary

#### Scenario: Object-only compiles are freestanding

- **WHEN** a math variant script compiles a vector object with `-c`
- **THEN** the object compiler invocation includes `-ffreestanding`, `-Os`,
  `-fno-builtin` and `-fno-tree-loop-distribute-patterns`
- **AND** its suite link is freestanding with the platform startup source

#### Scenario: No-op placeholder stays permitted

- **WHEN** a Windows build script for a Linux-only suite contains no compiler
  invocation and no unsupported assignment/construct, such as
  `tests/file_concurrent/build-windows-amd64.bat`
- **THEN** the script is a valid no-op placeholder and the runner skips that
  suite

#### Scenario: Build-script gate rejects hosted linkage

- **WHEN** a build script leaves the canonical rules or bounded grammar, or
  omits a required freestanding flag, optimization flag, codegen flag or source
- **THEN** the policy gate reports the normalized script path and its
  build-script rule and exits non-zero
