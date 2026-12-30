# Spec Delta: test-stdlib-cleanup

## MODIFIED Requirements

### Requirement: Canonical policy rule table

Both gates SHALL read one canonical rule table, `scripts/test-stdlib-policy.txt`,
as the only source of source-token and build-script rule lists: hosted entry
point, required compile/codegen/optimization/link flags,
subsystem/startup/env sources, allowed OS imports and forbidden flags. It SHALL
contain no exempt paths; single-valued keys appear once, list-valued
`build_allowed_import_lib`/`build_forbidden_flag` MAY repeat; LF-pinned,
CRLF-tolerant parsers.

#### Scenario: Both gates consume the same rule table

- **WHEN** either gate runs
- **THEN** it reads `scripts/test-stdlib-policy.txt` as its only source of rule
  lists
- **AND** an explicit `--rules <file>` / `-Rules <file>` override substitutes
  an alternate table without modifying the canonical file

#### Scenario: Rule table changes affect both gates identically

- **WHEN** a temporary alternate rule table adds the same entry and both gates
  run with that override against the same fixture scan root
- **THEN** both gates apply the new entry with identical verdicts
- **AND** the canonical table remains unchanged

#### Scenario: Canonical table lists are complete

- **WHEN** the canonical table is inspected
- **THEN** it contains all seven banned headers, forbidden call/object tokens,
  shared-forbidden header/symbol lists, platform macros, and the exact keys
  `hosted_entry_point=main`, `build_compile_required_flag=-ffreestanding`,
  `build_compile_required_optimization_flag=-Os`,
  `build_compile_required_no_builtin_flag=-fno-builtin`,
  `build_compile_required_no_tree_loop_distribute_patterns_flag=-fno-tree-loop-distribute-patterns`,
  `build_link_required_flag=-nostdlib`,
  `build_link_required_flag_windows=-Wl,--subsystem,console`,
  `build_link_required_startup_source_windows=arch/startup/windows-amd64/windows.c`,
  `build_link_required_startup_source_linux=arch/startup/linux-amd64/linux.c`,
  `build_link_required_env_source_linux=arch/config/linux-amd64/env.c`,
  `build_allowed_import_lib` for `kernel32`/`advapi32`/`ws2_32`/`mswsock`, and
  `build_forbidden_flag` for `-pthread`/`-static-libgcc`/`-shared-libgcc`/
  `-mwindows`/`-Wl,--subsystem,windows`/`-fbuiltin`/
  `-ftree-loop-distribute-patterns`
- **AND** it contains no `exempt_file` entries; every single-valued key
  (`hosted_entry_point`, `build_compile_required_flag`,
  `build_compile_required_optimization_flag`,
  `build_compile_required_no_builtin_flag`,
  `build_compile_required_no_tree_loop_distribute_patterns_flag`,
  `build_link_required_flag`, `build_link_required_flag_windows`,
  `build_link_required_startup_source_windows`,
  `build_link_required_startup_source_linux`,
  `build_link_required_env_source_linux`) appears once, while list-valued
  `build_allowed_import_lib` and `build_forbidden_flag` repeat for their
  canonical values

#### Scenario: List keys repeat and single-valued duplicates are rejected

- **WHEN** an alternate rule table repeats `build_allowed_import_lib`/
  `build_forbidden_flag` entries to add values, or repeats a single-valued
  build key such as `build_link_required_env_source_linux`,
  `build_compile_required_optimization_flag`,
  `build_compile_required_no_builtin_flag` or
  `build_compile_required_no_tree_loop_distribute_patterns_flag`
- **THEN** both gates accumulate all list-valued entries and apply them with
  identical verdicts
- **AND** both gates reject the repeated single-valued key as a rules-table
  error with identical non-zero exit and diagnostic

#### Scenario: CRLF rule tables are parsed identically

- **WHEN** an alternate rule table with CRLF line endings is passed through
  `--rules`/`-Rules`
- **THEN** both gates strip `\r` and surrounding whitespace and apply the same
  entries
- **AND** the canonical table itself is pinned to LF by `.gitattributes`

### Requirement: Policy gate parity fixtures

A checked-in parity fixture corpus under `scripts/test-stdlib-policy-cases/`
SHALL store payload files with a `.fixture` suffix (not tracked `.c`/`.h`, so
the format gate ignores them) and pin their bytes with `.gitattributes`; a
manifest SHALL define each case's expected exit status and findings. Both gates
SHALL run parity over the corpus and produce identical verdicts, paths and rule
names, including updated legacy cases, hosted-main, grammar, build-script,
optimization and codegen cases.

#### Scenario: Format gate ignores fixture corpus files

- **WHEN** `check-format.sh` or `check-format.bat` runs over tracked `.c`/`.h`
  files while `.fixture` corpus files contain unformatted `stdio` text
- **THEN** the fixture corpus files are not selected or reported by the format
  gate
- **AND** the format check passes without rewriting fixture bytes

#### Scenario: Gitattributes pins fixture bytes

- **WHEN** the parity fixture corpus is checked out on Linux or Windows with
  any `core.autocrlf` setting
- **THEN** `.gitattributes` keeps the corpus files' exact bytes unchanged

#### Scenario: Both gates agree on the parity fixture set

- **WHEN** the POSIX and Windows gates run parity mode over
  `scripts/test-stdlib-policy-cases/`
- **THEN** they produce identical pass/fail verdicts, normalized paths and rule
  names for every manifest entry

#### Scenario: Fixture coverage spans every banned category

- **WHEN** the fixture manifest is inspected
- **THEN** it includes failing cases for each existing banned category,
  hosted `main`, every build-script rule (including all forbidden flags, Linux
  `-lm`, Windows `-lmsvcrt`/`-luser32`, distinct missing startup/env, object
  `-c`, missing or non-canonical `-Os` optimization flag `build-missing-os`,
  missing `-fno-builtin`/`-fno-tree-loop-distribute-patterns`
  `build-missing-no-builtin`/`build-missing-no-tree-loop-distribute-patterns`,
  forbidden positive synthesis flags `-fbuiltin`/
  `-ftree-loop-distribute-patterns` `build-forbidden-flag` in both shell and
  batch forms, and bounded-grammar `build-unsupported-construct` fixtures in
  shell and batch forms for caret escapes (including inert lines, trailing
  spaces and quoted continuations), quote/caret scalar values, multi-token
  batch command words, `@` response-file tokens, shell brace expansion,
  shell assignment-prefixed commands, `IFS` assignments, unquoted shell array
  expansions, shell array-to-scalar reassignment, batch single-line `if`
  variable/compiler tails, batch `REM` trailing caret, and unsupported
  command-line single `&`/`|`, redirection, grouping, extra `@` and
  `call`/`eval` wrappers), and supported/unsupported grammar forms (arrays,
  multi-line quoted values, `$VAR`/`${VAR}`/`%VAR%`, `${CC}`, quoted
  continuations, canonical
  `SCRIPT_DIR`/`PROJECT_ROOT`/`%~dp0` including trailing-separator
  concatenations, variable-expanded required sources/includes
  `$PROJECT_ROOT/arch/...`/`$ROOT/arch/...`/`$SCRIPT_DIR/../../arch/...`
  alongside raw `../../arch/...`, an unsupported-assignment-only script with no
  compiler invocation, and unknown command substitution/undefined variable)
- **AND** passing cases cover allowed shared/seam includes and APIs, comments/
  strings containing `main`, `cli_main` sources, compliant Windows/Linux
  scripts (compiled with `-Os`, `-fno-builtin` and
  `-fno-tree-loop-distribute-patterns`, including the config/freestanding
  variable-expanded source forms and `shared-arch-i-scriptdir` include form)
  and no-op placeholders
- **AND** list-valued rule accumulation and duplicate single-valued rule-table
  rejection are covered by alternate-table checks in both gates
- **AND** no case relies on a test-source exemption path

#### Scenario: Fixture payload files use the fixture suffix

- **WHEN** the parity case corpus is inspected
- **THEN** every case payload file, including every build-script payload,
  SHALL carry the `.fixture` suffix
- **AND** no bare `.c`/`.h`/`.sh`/`.bat` payload remains under the cases tree

#### Scenario: Parity payloads contain literal valid script syntax

- **WHEN** a parity fixture script containing scalar quote/caret cases is
  inspected
- **THEN** its compiler line SHALL be valid shell/batch syntax without stray
  markdown backtick characters
- **AND** the fixture SHALL fail for the intended grammar rule

### Requirement: Test build-script gate enforces freestanding linkage

The policy gates SHALL audit every `tests/*/build-*-amd64*.sh`/`.bat` script
using the bounded build-script grammar and canonical test build-script rules,
including the required `-Os`, `-fno-builtin` and
`-fno-tree-loop-distribute-patterns` flags, reporting table-mapped findings
under the canonical rule names. Scripts with no compiler invocation and no
unsupported assignment/construct pass as no-op placeholders.

#### Scenario: Build-script findings use canonical rule names

- **WHEN** a build script violates any bounded-grammar or canonical linkage
  rule
- **THEN** its findings use the applicable names `build-unsupported-construct`,
  `build-missing-ffreestanding`, `build-missing-os`, `build-missing-no-builtin`,
  `build-missing-no-tree-loop-distribute-patterns`, `build-missing-nostdlib`,
  `build-missing-startup-source`, `build-missing-env-source`,
  `build-missing-console-subsystem`, `build-forbidden-flag` or
  `build-forbidden-import-lib`

#### Scenario: Compliant platform scripts pass

- **WHEN** a Windows script links with the startup unit, console subsystem,
  `-Os`, `-fno-builtin`, `-fno-tree-loop-distribute-patterns` and allowed OS
  import libraries, or a Linux script links with startup, `env.c`, `-Os`,
  `-fno-builtin`, `-fno-tree-loop-distribute-patterns` and no libraries
- **THEN** the gate accepts both scripts

#### Scenario: Supported grammar forms pass

- **WHEN** scripts use shell arrays (`SOURCES=(...)` plus `"${SOURCES[@]}"`),
  multi-line quoted scalar values, `$VAR`/`${VAR}`, `%VAR%`, `${CC}`/`$CC`/
  `%CC%`, quoted line continuations, canonical
  `SCRIPT_DIR="$(cd ... && pwd)"`/`PROJECT_ROOT`/`%~dp0`, trailing-separator
  batch concatenations (`%SCRIPT_DIR%test.exe`, `%SCRIPT_DIR%..\..\arch\...`,
  `%~dp0..\..\arch\...`) and shell `$SCRIPT_DIR/../../arch`/`${SCRIPT_DIR}/...`,
  variable-expanded required sources/includes
  (`$PROJECT_ROOT/arch/config/linux-amd64/env.c`,
  `$ROOT/arch/startup/linux-amd64/linux.c`, `$SCRIPT_DIR/../../arch/file/linux-amd64`)
  versus raw relative tokens (`../../arch/...`), comments and heredoc skip form
  from the bounded grammar
- **THEN** variable-expanded tokens normalize once to scan-root-relative paths
  (never double-prefixed with `tests/<suite>`), raw relative tokens resolve
  against `tests/<suite>`, and the gate applies all rules correctly

#### Scenario: Unsupported construct is rejected

- **WHEN** an assignment or compiler invocation uses an unknown command
  substitution/backtick, undefined or unsupported variable syntax, or
  redirection/pipe inside a compiler invocation
- **THEN** the gate reports `build-unsupported-construct` and exits non-zero

#### Scenario: Batch inline caret escapes are rejected script-wide

- **WHEN** any line of a Windows batch build script, including inert commands,
  assignments and `REM`/`::` lines, contains an unquoted inline `^` other than
  a trailing line-continuation caret that is the final character of the line
  without trailing spaces/tabs (for example `-f^builtin`,
  `-ftree-loop-distribute-^patterns`, `echo hello^world`, a caret followed by
  spaces/tabs, or a `REM` line ending in `^`)
- **THEN** the gate reports `build-unsupported-construct` and exits non-zero
- **AND** quoted literal `^` characters remain accepted and a trailing caret
  inside an open quote is not treated as continuation
- **AND** a `REM` line's trailing `^` is not joined onto the next line, which
  is audited as its own command

#### Scenario: GCC response-file arguments are rejected

- **WHEN** a shell or batch compiler invocation contains a token starting with
  `@` (for example `@flags.rsp`), including on main, helper or `-c`
  invocations
- **THEN** the gate reports `build-unsupported-construct` and exits non-zero

#### Scenario: Batch scalar quote/caret values and multi-token command words are rejected

- **WHEN** a batch scalar assignment value contains `^` or `"`, expansion
  leaves unbalanced quote state, or a batch command word expands to multiple
  tokens such as `set CC=gcc -fno-builtin` followed by `%CC%`
- **THEN** the gate reports `build-unsupported-construct` and exits non-zero

#### Scenario: Shell brace expansion is rejected

- **WHEN** a shell build script contains an unquoted `{` or `}` outside a
  `${...}` parameter expansion, including `{@,@}flags.rsp` or
  `{-fbuiltin,test.c}`
- **THEN** the gate reports `build-unsupported-construct` and exits non-zero

#### Scenario: Every command line is validated for unsupported syntax

- **WHEN** any shell or batch command line, including inert or non-compiler
  commands, contains an unsupported unquoted single `&`/`|`, redirection
  `>`/`<` outside the confined heredoc form, grouping parentheses outside
  supported shell array/canonical assignment forms or batch inert `if` block
  forms, an extra leading `@` echo prefix, or a command-executing wrapper such
  as `call`, `eval`, `source`, `.` or `exec`
- **THEN** the gate reports `build-unsupported-construct` and exits non-zero
  instead of skipping the line or wrapper tail

#### Scenario: Shell assignment-prefixed commands and IFS assignments are rejected

- **WHEN** a shell assignment's RHS is followed by unquoted whitespace and a
  command tail (such as `A=1 $C ...`, `CFLAGS=-O2 $CC ... -fbuiltin` or
  `CFLAGS=-O2 cc ... @flags.rsp`), or a shell assignment assigns `IFS`
  (such as `IFS=,`)
- **THEN** the gate reports `build-unsupported-construct` and exits non-zero
  instead of treating the line as a pure scalar assignment

#### Scenario: Shell array expansion and reassignment are strict

- **WHEN** a shell script expands an array unquoted (`${ARR[@]}` or
  `${ARR[*]}`) instead of `"${ARR[@]}"`/`"${ARR[*]}"`, or reassigns a name
  previously assigned as an array to a scalar (`X=(a b)` then `X=plain`)
- **THEN** the gate reports `build-unsupported-construct` and exits non-zero
- **AND** quoted array expansion `"${ARR[@]}"`/`"${ARR[*]}"` remains accepted

#### Scenario: Batch single-line if tails and REM lines are restricted

- **WHEN** a batch single-line `if` command tail is not a literal safe form
  (block opener `if ... (`, literal `echo` or literal `exit /b <N>`), such as
  a variable-expanded or compiler tail (`if 1==1 %C% ...`,
  `if exist test.c %CC% ... @flags.rsp`), or a `REM` line contains an unquoted
  inline caret
- **THEN** the gate reports `build-unsupported-construct` and exits non-zero
- **AND** allowed block opener and literal safe tails remain accepted and lines
  after a `REM` line are audited independently

#### Scenario: Missing freestanding flag is rejected

- **WHEN** a compiler invocation omits `-ffreestanding` or a linking
  invocation omits `-nostdlib`
- **THEN** the gate reports `build-missing-ffreestanding` or
  `build-missing-nostdlib` respectively

#### Scenario: Missing or non-canonical optimization flag is rejected

- **WHEN** any compiler invocation, including an object-only `-c` compile or a
  helper link, omits `-Os`, uses another optimization flag such as `-O0`,
  `-O2` or `-Og`, or carries more than one optimization flag
- **THEN** the gate reports `build-missing-os` and exits non-zero

#### Scenario: Missing codegen flags are rejected

- **WHEN** any compiler invocation, including an object-only `-c` compile or a
  helper link, omits `-fno-builtin` or `-fno-tree-loop-distribute-patterns`
- **THEN** the gate reports the distinct `build-missing-no-builtin` or
  `build-missing-no-tree-loop-distribute-patterns` rule respectively and exits
  non-zero

#### Scenario: Missing startup or environment source is rejected

- **WHEN** a Windows link omits `arch/startup/windows-amd64/windows.c` or its
  console subsystem flag, or a Linux link omits
  `arch/startup/linux-amd64/linux.c` or `arch/config/linux-amd64/env.c`
- **THEN** the gate reports the distinct `build-missing-startup-source`,
  `build-missing-env-source` or `build-missing-console-subsystem` rule
  determined by the matching table key

#### Scenario: Forbidden link flags and libraries are rejected

- **WHEN** any compiler invocation uses `-pthread`, `-static-libgcc`,
  `-shared-libgcc`, `-mwindows`, `-Wl,--subsystem,windows`, `-fbuiltin`,
  `-ftree-loop-distribute-patterns`, any Linux `-l*` flag such as `-lm`, or
  any Windows `-l*` library outside the allowed OS import list such as
  `-lmsvcrt` or `-luser32`
- **THEN** the gate reports `build-forbidden-flag` or
  `build-forbidden-import-lib` and exits non-zero

#### Scenario: Synthesis-enabling positive flags are rejected

- **WHEN** any compiler invocation contains `-fbuiltin` or
  `-ftree-loop-distribute-patterns`, including when the matching negative flag
  is also present and regardless of token order
- **THEN** the gate reports `build-forbidden-flag` and exits non-zero

#### Scenario: Object-only math compiles are freestanding

- **WHEN** the math variant build scripts compile vector objects with `-c`
- **THEN** each object compile includes `-ffreestanding`, `-Os`, `-fno-builtin`
  and `-fno-tree-loop-distribute-patterns`
- **AND** the suite link satisfies the canonical link rules

#### Scenario: No-op placeholder scripts pass

- **WHEN** a Windows build script for a Linux-only suite contains no compiler
  invocation and no unsupported assignment/construct, such as
  `tests/file_concurrent/build-windows-amd64.bat`
- **THEN** the gate accepts it as a placeholder
- **AND** the runner still reports the suite as skipped

#### Scenario: Unsupported assignment-only script is rejected

- **WHEN** a script has zero compiler invocations but contains an assignment
  outside the bounded grammar (for example `CMD=$(...)` or an undefined
  variable)
- **THEN** the gate reports `build-unsupported-construct` and exits non-zero
  rather than treating it as a placeholder

## ADDED Requirements

### Requirement: Tests compile at -Os and rewrite memory intrinsic emissions

Every suite and helper test source SHALL be compiled with `-Os`, `-fno-builtin`
and `-fno-tree-loop-distribute-patterns` so GCC cannot synthesize byte loops
in tests or `fun_memory_*` into unresolved `mem*` calls. If a compiler still
emits an undefined `memcpy`, `memset`, `memmove` or `memcmp` reference, the
test source SHALL be rewritten to use the matching `fun_memory_*` primitive;
`freestanding-runtime` owns the startup-symbol prohibition.

#### Scenario: Test build scripts compile with anti-synthesis flags

- **WHEN** a suite or helper test build script is audited
- **THEN** every compiler invocation includes `-Os`, `-fno-builtin` and
  `-fno-tree-loop-distribute-patterns` as required by the canonical
  build-script rules

#### Scenario: Byte loops are not synthesized into memory calls

- **WHEN** test code or a `fun_memory_*` implementation contains byte loops and
  the test links freestanding with the required flags
- **THEN** the compiler SHALL NOT emit unresolved `memcpy`/`memset`/`memmove`/
  `memcmp` calls from those loops
- **AND** the link SHALL succeed without startup intrinsics, libc or libgcc

#### Scenario: Undefined memory intrinsic is fixed in test code

- **WHEN** a test compiled with the required flags still fails to link with an
  undefined reference to `memcpy`, `memset`, `memmove` or `memcmp`
- **THEN** the test source SHALL be changed to use the matching `fun_memory_*`
  primitive (with `fun_memory_copy` handling overlap)
- **AND** the test SHALL link and pass without startup intrinsics, libc or
  libgcc
- **AND** direct calls to the banned C names SHALL remain rejected by the
  source policy
