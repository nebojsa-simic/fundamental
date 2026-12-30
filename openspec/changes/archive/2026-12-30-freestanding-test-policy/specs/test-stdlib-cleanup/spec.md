# Spec Delta: test-stdlib-cleanup

## MODIFIED Requirements

### Requirement: Test files use library primitives only

Suite-built test sources SHALL NOT include or call functions/macros/objects
from `<stdio.h>`, `<stdlib.h>`, `<string.h>`, `<assert.h>`, `<math.h>`,
`<ctype.h>` or `<time.h>`. Tests SHALL use `fun_console_write`/
`fun_console_write_line` for output, `fun_memory_*` for memory, `fun_string_*`
plus `fun_string_from_hex` for strings, `check_int` or error-check macros for
validation, `fun_read_file_in_memory` for file reads, `fun_math_*` for math,
and `fun_timing_*`/`fun_async_await*` for time/waits.

#### Scenario: No stdio includes remain

- **WHEN** any suite-built test `.c` or `.h` file in `tests/` is inspected
- **THEN** it includes no `<stdio.h>`, `<stdlib.h>`, `<string.h>`,
  `<assert.h>`, `<math.h>`, `<ctype.h>` or `<time.h>`
- **AND** a shared source includes only the clarified shared allow-list
  (fundamental headers, repository-local test helper headers,
  library-internal headers under `src/`, and `<stdint.h>` / `<stddef.h>` /
  `<stdbool.h>` for type definitions)

#### Scenario: Console output uses library

- **WHEN** any test prints a result or status message
- **THEN** it calls `fun_console_write` or `fun_console_write_line`

#### Scenario: Memory operations use library

- **WHEN** any test allocates, frees, copies, fills or compares memory
- **THEN** it calls `fun_memory_allocate`, `fun_memory_free`,
  `fun_memory_copy`, `fun_memory_fill` or `fun_memory_compare`

#### Scenario: String comparison uses library

- **WHEN** any test compares or measures strings
- **THEN** it calls `fun_string_compare`, `fun_string_length`,
  `fun_string_copy`, `fun_string_template` or another `fun_string_*` helper
  instead of `strcmp`, `strlen` or `strcpy`

#### Scenario: Hex decoding uses library

- **WHEN** a test decodes hexadecimal text into bytes
- **THEN** it calls `fun_string_from_hex` instead of `sscanf` or manual
  `strtol` conversion

#### Scenario: Character classification and timing use library primitives

- **WHEN** a test classifies characters or measures time
- **THEN** it uses explicit byte comparisons or library string helpers instead
  of `<ctype.h>`, and `fun_timing_now_ns` / `fun_timing_now_unix` /
  `fun_async_await*` instead of `<time.h>`

#### Scenario: File I/O verification uses library read

- **WHEN** a file-related test verifies written content
- **THEN** it calls `fun_read_file_in_memory` instead of `fopen` / `fread` /
  `fclose`

#### Scenario: File fixtures are pre-created

- **WHEN** a file-related test needs an existing file on disk
- **THEN** the file is checked into the repository as a fixture or created
  through the test-only fixture seam rather than with `fopen` / `fwrite` at
  test time

#### Scenario: Validation uses check_int pattern

- **WHEN** a test validates a condition
- **THEN** it uses a `check_int` wrapper or error-check macro rather than the
  `assert()` macro from `<assert.h>`

#### Scenario: Floating-point reference math uses library

- **WHEN** a test computes reference floating-point values
- **THEN** it calls `fun_math_*` functions or compares against checked-in
  golden data instead of `<math.h>` functions

### Requirement: Test source policy gate

Both the POSIX and Windows gates SHALL walk all `.c` and `.h` files under
`tests/` without file exemptions and all `tests/*/build-*-amd64*` build
scripts, report every violation as a normalized `<path>:<rule>` finding, and
print audited file and script counts on success. A gate SHALL exit 0 only when
violations are zero and at least one source file was audited, and non-zero on
any violation, empty source scan or parity mismatch.

#### Scenario: Clean tree passes the gate

- **WHEN** the policy gate runs on a tree whose test sources and build scripts
  comply
- **THEN** it exits 0
- **AND** reports the policy check passed with audited source-file and
  build-script counts

#### Scenario: Violations are reported per file and rule

- **WHEN** a test source or build script contains a forbidden C stdlib token,
  a hosted `main` entry point, an unsupported build construct or a
  non-freestanding build invocation
- **THEN** the gate reports the normalized offending path and rule name
- **AND** exits non-zero

#### Scenario: Ignored-looking test sources are still scanned

- **WHEN** a file matching `.gitignore` patterns such as
  `tests/thread-diagnostic/diag_foo.c` exists under the scan root and violates
  the policy
- **THEN** the gate scans it with an ignore-independent filesystem walk and
  reports the violation

#### Scenario: Seam allowance is enforced by the gate

- **WHEN** a seam unit uses a native OS header or API for an allowed OS-specific
  case
- **THEN** the gate accepts it
- **AND** when a seam unit includes or calls a forbidden C stdlib token the
  gate flags it

#### Scenario: Empty scan fails

- **WHEN** the gate finds no `.c` or `.h` file under `tests/` to audit
- **THEN** it reports `No suite-built test source found to audit` and exits
  non-zero

### Requirement: Canonical policy rule table

Both gates SHALL read one canonical rule table, `scripts/test-stdlib-policy.txt`,
as the only source of source-token and build-script rule lists: hosted entry
point, required flags/subsystem/startup/env sources, allowed OS imports and
forbidden flags. It SHALL contain no exempt paths; single-valued keys appear
once, list-valued `build_allowed_import_lib`/`build_forbidden_flag` MAY repeat;
LF-pinned, CRLF-tolerant parsers.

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
  `build_link_required_flag=-nostdlib`,
  `build_link_required_flag_windows=-Wl,--subsystem,console`,
  `build_link_required_startup_source_windows=arch/startup/windows-amd64/windows.c`,
  `build_link_required_startup_source_linux=arch/startup/linux-amd64/linux.c`,
  `build_link_required_env_source_linux=arch/config/linux-amd64/env.c`,
  `build_allowed_import_lib` for `kernel32`/`advapi32`/`ws2_32`/`mswsock`, and
  `build_forbidden_flag` for `-pthread`/`-static-libgcc`/`-shared-libgcc`/
  `-mwindows`/`-Wl,--subsystem,windows`
- **AND** it contains no `exempt_file` entries; every single-valued key
  (`hosted_entry_point`, `build_compile_required_flag`,
  `build_link_required_flag`, `build_link_required_flag_windows`,
  `build_link_required_startup_source_windows`,
  `build_link_required_startup_source_linux`,
  `build_link_required_env_source_linux`) appears once, while list-valued
  `build_allowed_import_lib` and `build_forbidden_flag` repeat for their
  canonical values

#### Scenario: List keys repeat and single-valued duplicates are rejected

- **WHEN** an alternate rule table repeats `build_allowed_import_lib`/
  `build_forbidden_flag` entries to add values, or repeats a single-valued
  build key such as `build_link_required_env_source_linux`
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
names, including updated legacy cases, hosted-main, grammar and build-script
cases.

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
  `-c`), and supported/unsupported grammar forms (arrays, multi-line quoted
  values, `$VAR`/`${VAR}`/`%VAR%`, `${CC}`, quoted continuations, canonical
  `SCRIPT_DIR`/`PROJECT_ROOT`/`%~dp0` including trailing-separator
  concatenations, variable-expanded required sources/includes
  `$PROJECT_ROOT/arch/...`/`$ROOT/arch/...`/`$SCRIPT_DIR/../../arch/...`
  alongside raw `../../arch/...`, an unsupported-assignment-only script with no
  compiler invocation, and unknown command substitution/undefined variable)
- **AND** passing cases cover allowed shared/seam includes and APIs, comments/
  strings containing `main`, `cli_main` sources, compliant Windows/Linux
  scripts (including the config/freestanding variable-expanded source forms
  and `shared-arch-i-scriptdir` include form) and no-op placeholders
- **AND** list-valued rule accumulation and duplicate single-valued rule-table
  rejection are covered by alternate-table checks in both gates
- **AND** no case relies on a test-source exemption path

## ADDED Requirements

### Requirement: All test executables are freestanding binaries

Every executable built from repository test sources - suite `test` binaries
and helper binaries - SHALL be a freestanding binary conforming to the canonical
test build-script rules in `build-script-hygiene`, defining `cli_main` rather
than a hosted `main`, and depending only on OS import libraries on Windows or
raw syscalls on Linux. No hosted test binary and no hosted "pure API suite"
exception SHALL exist.

#### Scenario: Windows suite builds freestanding

- **WHEN** a Windows suite build script links its test executable
- **THEN** the invocation satisfies the canonical test build-script rules and
  links `cli_main` with `arch/startup/windows-amd64/windows.c`
- **AND** it links only allowed OS import libraries

#### Scenario: Linux suite builds freestanding

- **WHEN** a Linux suite build script links its test executable
- **THEN** the invocation satisfies the canonical test build-script rules and
  links `cli_main` with `arch/startup/linux-amd64/linux.c` and
  `arch/config/linux-amd64/env.c`
- **AND** it links no `-l*` library or `-pthread` flag

#### Scenario: Helper and extra binaries are freestanding

- **WHEN** a suite builds helper binaries such as `argv_child`,
  `startup_argv_child` or multiple `path_type` executables
- **THEN** every helper/executable link satisfies the same canonical
  freestanding rules and platform startup linkage

#### Scenario: No hosted test category

- **WHEN** a test source defines a hosted `main`, or a build script omits
  `-nostdlib`, startup linkage or a required platform flag
- **THEN** the policy gate rejects it and no hosted test binary exception is
  granted

### Requirement: Test entry points define cli_main

Every suite or helper entry source under `tests/` SHALL define
`int cli_main(int argc, const char **argv)` with unused parameters marked
unused, matching the arch startup declaration. No scanned `tests/` source or
header code SHALL contain a hosted `main` entry point; `tests/startup/test.c`
SHALL keep only its `cli_main`. The unreferenced
`tests/hashmap/test_custom_types.c` SHALL be removed.

#### Scenario: Converted suite receives arguments through cli_main

- **WHEN** a freestanding test binary whose entry defines
  `cli_main(int argc, const char **argv)` runs
- **THEN** the arch startup unit delivers the process arguments to `cli_main`
- **AND** argument-dependent suites such as `config` child re-exec and
  `process` argv checks pass

#### Scenario: Startup test has no hosted wrapper

- **WHEN** `tests/startup/test.c` is inspected
- **THEN** it defines only `cli_main` and has no `main` wrapper
- **AND** the startup unit runs `fun_startup_run` before `cli_main`

#### Scenario: Config helper signatures accept const argv

- **WHEN** the config suite entry is converted
- **THEN** its platform helper declarations and implementations accept
  `const char **argv` and the suite builds and passes freestanding

#### Scenario: Dead hosted entry is removed

- **WHEN** the worktree and Git index are inspected
- **THEN** `tests/hashmap/test_custom_types.c` is absent
- **AND** no build script references it

### Requirement: Source policy rejects hosted main

Both source policy gates SHALL report any whole-word `main` identifier followed
by `(` in code in any scanned `.c`/`.h` file under `tests/` as `hosted-main`,
ignoring comments and string/character literals, with no file exemption. A
source defining `cli_main` without `main` SHALL pass; hidden aliases/casts
remain the documented token-scan limitation.

#### Scenario: Hosted main definition is rejected

- **WHEN** a scanned source contains `int main(void)` or
  `int main(int argc, char **argv)` in code
- **THEN** the gate reports `<path>:hosted-main` and exits non-zero

#### Scenario: main in comments or literals is ignored

- **WHEN** `main(` appears only inside a comment or string literal, or as a
  test name such as `test_main` in a shared source
- **THEN** the gate does not report `hosted-main`

#### Scenario: cli_main source passes

- **WHEN** a scanned source defines
  `int cli_main(int argc, const char **argv)` and contains no `main(` call
- **THEN** the gate accepts it

### Requirement: Test build-script gate enforces freestanding linkage

The policy gates SHALL audit every `tests/*/build-*-amd64*.sh`/`.bat` script
using the bounded build-script grammar and canonical test build-script rules,
reporting table-mapped findings under the canonical rule names. Scripts with
no compiler invocation and no unsupported assignment/construct pass as no-op
placeholders.

#### Scenario: Build-script findings use canonical rule names

- **WHEN** a build script violates any bounded-grammar or canonical linkage
  rule
- **THEN** its findings use the applicable names `build-unsupported-construct`,
  `build-missing-ffreestanding`, `build-missing-nostdlib`,
  `build-missing-startup-source`, `build-missing-env-source`,
  `build-missing-console-subsystem`, `build-forbidden-flag` or
  `build-forbidden-import-lib`

#### Scenario: Compliant platform scripts pass

- **WHEN** a Windows script links with the startup unit, console subsystem and
  allowed OS import libraries, or a Linux script links with startup and
  `env.c` and no libraries
- **THEN** the gate accepts both scripts

#### Scenario: Supported grammar forms pass

- **WHEN** scripts use shell arrays (`SOURCES=(...)` plus `${SOURCES[@]}`),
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

#### Scenario: Missing freestanding flag is rejected

- **WHEN** a compiler invocation omits `-ffreestanding` or a linking
  invocation omits `-nostdlib`
- **THEN** the gate reports `build-missing-ffreestanding` or
  `build-missing-nostdlib` respectively

#### Scenario: Missing startup or environment source is rejected

- **WHEN** a Windows link omits `arch/startup/windows-amd64/windows.c` or its
  console subsystem flag, or a Linux link omits
  `arch/startup/linux-amd64/linux.c` or `arch/config/linux-amd64/env.c`
- **THEN** the gate reports the distinct `build-missing-startup-source`,
  `build-missing-env-source` or `build-missing-console-subsystem` rule
  determined by the matching table key

#### Scenario: Forbidden link flags and libraries are rejected

- **WHEN** any compiler invocation uses `-pthread`, `-static-libgcc`,
  `-shared-libgcc`, `-mwindows`, `-Wl,--subsystem,windows`, any Linux `-l*`
  flag such as `-lm`, or any Windows `-l*` library outside the allowed OS
  import list such as `-lmsvcrt` or `-luser32`
- **THEN** the gate reports `build-forbidden-flag` or
  `build-forbidden-import-lib` and exits non-zero

#### Scenario: Object-only math compiles are freestanding

- **WHEN** the math variant build scripts compile vector objects with `-c`
- **THEN** each object compile includes `-ffreestanding`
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

### Requirement: Platform seams link without hosted libc

Platform seam units and their helpers SHALL link in freestanding test binaries
without hosted libc symbols. Linux seams SHALL resolve their allowed POSIX
scaffolding only through raw syscalls in the test-only
`tests/test_sys_linux-amd64.c` unit or library primitives; the page-size seam
SHALL read page size from `/proc/self/auxv` `AT_PAGESZ` and the filesystem seam
SHALL use startup-captured envp; Windows seam units SHALL use Win32 APIs with
no POSIX calls.

#### Scenario: Linux seams link with raw-syscall support

- **WHEN** the Linux build script for a seam suite such as `config`, `error`,
  `fileRead`, `fileHandle`, `filesystem`, `http`, `network` or `thread-pool`
  includes `tests/test_sys_linux-amd64.c`
- **THEN** the suite links freestanding with no undefined POSIX or `pthread`
  symbol

#### Scenario: Page-size seam avoids sysconf

- **WHEN** `tests/file_page_size` builds and runs on Linux without libc
- **THEN** its seam obtains the kernel page size from `/proc/self/auxv`
  `AT_PAGESZ`
- **AND** the suite passes with no undefined/imported libc `sysconf` symbol
  (`nm -u` on the seam object has no exact `sysconf` entry; the defined helper
  `test_page_size_sysconf` name may remain)

#### Scenario: Windows file seams use Win32 calls

- **WHEN** `tests/fileRead`, `tests/fileWrite` or `tests/fileAppendRing` builds
  on Windows
- **THEN** its seam uses `CreateFileA`, `WriteFile`, `CloseHandle`,
  `DeleteFileA` and `SetFileAttributesA` for fixture create/write/delete/read-only
  handling instead of `open`, `write`, `close`, `unlink` or `chmod`
- **AND** read-only write rejection and cleanup expectations still pass

#### Scenario: Missing support unit fails the link

- **WHEN** a Linux seam suite that needs POSIX scaffolding is linked without
  `tests/test_sys_linux-amd64.c`
- **THEN** the link fails with an undefined reference and does not fall back to
  a hosted library

### Requirement: Host-only math tools live outside tests

The host-only tools `tools/math/generate_golden.c` and
`tools/math/debug_q8.c` SHALL live outside `tests/`, keep host C stdlib usage
and working relative targets: generate_golden writes
`../../tests/math/test_data` when run from `tools/math/`, and debug_q8 includes
`../../tests/math/test_harness.h` and
`../../tests/math/test_data/q8_dequant_f32_golden.h`. No suite builds or gate
scans them; no `tests/` file is exempt.

#### Scenario: Tools live outside tests and keep host stdlib usage

- **WHEN** the repository is inspected after the change
- **THEN** `tools/math/generate_golden.c` and `tools/math/debug_q8.c` exist
  under `tools/math/` and keep their host C stdlib includes/calls
- **AND** no suite build script compiles them and the policy gate does not
  scan them

#### Scenario: Golden generator targets tests/math/test_data

- **WHEN** `tools/math/generate_golden.c` is compiled as a host tool under
  gnu17/default host headers (or equivalent `-D_DEFAULT_SOURCE`) and run from a
  `tools/math/` working directory under a temporary root containing
  `tests/math/test_data/`
- **THEN** requesting one generator (for example `sqrt`) writes
  `tests/math/test_data/sqrt_golden.h` relative to that root
- **AND** tracked golden files are not modified by the check

#### Scenario: Debug tool resolves math headers and includes

- **WHEN** `tools/math/debug_q8.c` is compiled as a host tool from the repo
  root with the math sources including `arch/math/scalar/vector.c` and
  `arch/math/scalar/vector_mxfp4.c` and run
- **THEN** it resolves `../../tests/math/test_harness.h` and
  `../../tests/math/test_data/q8_dequant_f32_golden.h`, links the scalar CPU
  kernels and runs with exit 0

#### Scenario: No test-source exemption remains

- **WHEN** a hosted `main` definition exists under `tests/math/tools/` or any
  other path under `tests/`
- **THEN** the source policy gate scans it and reports its findings including
  `hosted-main`
- **AND** the canonical rule table contains no exempt path entries

### Requirement: Policy gate fixture scan-root and manifest semantics

Each parity manifest case SHALL materialize its `.fixture` payload mini-tree
into a fresh temporary scan root (stripping `.fixture` from paths) and run the
gate with that root. `tests/`, the `arch/` fixture index, suite build scripts
and policy inputs SHALL resolve under the scan root; the rule table SHALL
resolve from the repository root unless overridden; no exempt paths exist. The
empty-scan case SHALL contain no `.c`/`.h` files under `tests/` and expect the
empty-scan diagnostic.

#### Scenario: Each case gets an isolated scan root

- **WHEN** the parity harness materializes a manifest case
- **THEN** it copies the case tree to a fresh temporary directory, strips
  `.fixture` from each path, runs the gate against that directory, and removes
  the temporary directory afterwards
- **AND** findings paths are normalized relative to that scan root
- **AND** one failing case cannot leak violations into another

#### Scenario: Arch fixture index and build scripts resolve under the scan root

- **WHEN** a fixture case contains `arch/file/linux-amd64/overflow_check.h.fixture`
  and a compliant `tests/file_overflow/build-linux-amd64.sh.fixture` with a
  matching `-I` directory and a source including `"overflow_check.h"`
- **THEN** the materialized scan root's `arch/` fixture index and build script
  make the include resolve to `arch/` and the gate reports the shared
  arch-header rule

#### Scenario: Math tools under tests are audited without exemption

- **WHEN** a fixture case contains `tests/math/tools/generate_golden.c` with a
  hosted `main` and `tests/math/debug_q8.c` with a hosted `main`
- **THEN** both paths resolve under the scan root and are audited as ordinary
  test sources, each reporting its policy findings including `hosted-main`
- **AND** the gate exits non-zero

#### Scenario: Empty-scan case is explicitly defined

- **WHEN** the manifest's empty-scan case has no `.c`/`.h` files under `tests/`
  after materialization (for example only a no-op build-script fixture)
- **THEN** the gate prints `No suite-built test source found to audit` and
  exits non-zero
- **AND** the manifest expects that diagnostic explicitly

#### Scenario: Manifest schema, rule-table source and project stubs

- **WHEN** a manifest row is inspected
- **THEN** it has exactly the `case`, `expected_exit`, `expected_findings`
  columns
- **AND** parity execution uses the repository canonical rule table; alternate
  tables are exercised only through the CLI `--rules`/`-Rules` override
- **AND** passing cases that include project headers ship materialized
  `.h.fixture` stub files under `include/fundamental/`, `src/` or `tests/`

## REMOVED Requirements

### Requirement: Host-only math tools are exempt

**Reason**: The test policy removes all test-source exemptions. The two
host-only math tools move to `tools/math/` with corrected relative paths so no
`.c`/`.h` under `tests/` is exempt from the gate.

**Migration**: Use `tools/math/generate_golden.c` and `tools/math/debug_q8.c`
as host-only tools outside `tests/`, remove the `exempt_file` entries/category
from the canonical rule table, and audit any file under `tests/` including
`tests/math/tools/*` without exemption.

### Requirement: Fixture scan-root and manifest semantics

**Reason**: Reissued under a new requirement name without the removed
`Exempt paths resolve under the scan root` wording, to match the no-exemption
policy and the accepted tools-under-tests behavior.

**Migration**: Use `Policy gate fixture scan-root and manifest semantics`,
which keeps isolated materialization, arch fixture index/build-script
resolution, empty-scan diagnostics and manifest schema, and audits math tools
placed under `tests/` as ordinary sources with `hosted-main` findings.