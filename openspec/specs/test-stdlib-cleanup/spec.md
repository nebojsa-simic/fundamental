# test-stdlib-cleanup Specification

## Purpose
Ensuring test files use only library primitives rather than the C standard library, for portability.

## Requirements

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

### Requirement: Shared test sources stay platform-neutral

Shared test source and header files (any scanned `.c`/`.h` file whose basename
does not contain `_linux` or `_windows`) SHALL include only fundamental,
repository-local test helper, and library-internal `src/` project headers in
quoted `"..."` form, plus `<stdint.h>`, `<stddef.h>`, `<stdbool.h>` in angle
form. They SHALL NOT include C stdlib or OS/arch headers in either form and
SHALL NOT use platform conditional compilation.

#### Scenario: Shared source allow-list is accepted

- **WHEN** a shared suite-built `.c` or `.h` file includes fundamental headers, a local test header such as `test_harness.h` or `../file_fixture.h`, a library-internal header under `src/`, and `<stdint.h>` / `<stddef.h>` / `<stdbool.h>`
- **THEN** those includes satisfy the policy

#### Scenario: Shared C stdlib and OS/arch headers are rejected in both quote forms

- **WHEN** a shared test source includes `<stdio.h>` or `"stdio.h"`, `<errno.h>` or `"errno.h"`, `<windows.h>` or `"windows.h"`, `<unistd.h>` or `"unistd.h"`, or another forbidden header from the canonical table in either `<...>` or `"..."` form
- **THEN** the source violates the test source policy

#### Scenario: Shared arch headers reached through a quoted name or -I are rejected

- **WHEN** a shared source includes `../../arch/file/linux-amd64/page_size.h`, or includes `"overflow_check.h"` while its suite build script adds `-I ../../arch/file/linux-amd64` (or the equivalent Windows `/I` path)
- **THEN** the include is classified as an arch header and the source violates the policy

#### Scenario: Public fundamental arch headers remain allowed

- **WHEN** a shared source includes `"fundamental/arch/tls.h"` or another public header that resolves under `include/fundamental/`
- **THEN** the include is allowed

#### Scenario: Shared platform conditionals are rejected

- **WHEN** a shared test source contains a preprocessor conditional on any platform macro in the canonical table
- **THEN** the source violates the test source policy

#### Scenario: Platform macro text outside a conditional is not a violation

- **WHEN** a platform macro name appears in ordinary code, a comment or a string but not in a `#if`/`#ifdef`/`#ifndef`/`#elif` condition of a shared source
- **THEN** it is not reported as a platform conditional violation

#### Scenario: OS-specific behavior moves to a seam unit

- **WHEN** shared test code needs symlink creation, ACL or permission setup, page size, error mapping, raw socket behavior, OS threading or OS sleep timing
- **THEN** the shared source calls a portable test interface implemented by a platform seam unit
- **AND** the platform build script compiles the matching seam unit

### Requirement: Platform seam units use native OS APIs only when OS-specific

Seam units (scanned `.c`/`.h` files with basename `_linux`/`_windows` tags)
SHALL NOT include or call banned C stdlib headers, functions, macros or
objects. Seams MAY use native OS headers/APIs for OS-specific test scaffolding
and operations the library does not provide: env/process/cwd/temp/rename/move,
named pipes/FIFOs/symlinks, ACL/ownership/permissions, error mapping, page
size, sockets/threads/sleep, native file create/delete/stat/listing lacking a
semantic library equivalent.

#### Scenario: Native OS API allowed for an OS-specific case

- **WHEN** a seam unit includes native headers such as `<windows.h>`, `<unistd.h>`, `<fcntl.h>`, `<sys/stat.h>`, `<sys/time.h>`, `<pthread.h>`, `<sys/socket.h>` or `<winsock2.h>` to implement env access (`SetEnvironmentVariableA`, `fork`/`execve`/`waitpid`), cwd changes (`chdir`/`SetCurrentDirectoryA`), temp names (`GetTempPathA`/`GetTempFileNameA`), moves/renames (POSIX `rename`/`renameat`; Windows `MoveFileA`/`MoveFileExA`), named pipes/FIFOs/symlinks, ACL/ownership/permissions, file create/delete (`open` without truncate, `unlink`, `CreateFileA` without truncate, `DeleteFileA`), unexposed stat/listing metadata, error mapping, page size, raw socket/thread peer or OS thread/sleep helpers
- **THEN** the seam unit satisfies the policy
- **AND** the banned seven C stdlib headers/calls/objects remain rejected unconditionally

#### Scenario: Banned C stdlib headers are rejected unconditionally in seam units

- **WHEN** a seam unit includes any of the seven banned C stdlib headers in `<...>` or `"..."` form, including `"string.h"`
- **THEN** the seam unit violates the policy regardless of whether a platform wrapper exists

#### Scenario: Banned C stdlib calls and objects are rejected in seam units

- **WHEN** a seam unit calls a forbidden C stdlib function or references a forbidden C stdlib object such as `printf(`, `memcpy(`, `strcmp(`, `malloc(`, `assert(` or `stdout`
- **THEN** the seam unit violates the policy and library primitives are required instead

#### Scenario: Seam classification applies to .c and .h basenames

- **WHEN** a scanned file is named `helper_linux-amd64.h`, `test_windows.c` or `file_fixture_windows-amd64.c`
- **THEN** its basename contains `_linux` or `_windows` and it is classified as a seam unit
- **AND** a file such as `platform_tests.h` or `test_config.c` is classified as shared

#### Scenario: Seam units do not bypass shared rules for untagged files

- **WHEN** a file is shared between platforms but its basename contains no `_linux` or `_windows` tag
- **THEN** it is treated as a shared source and the shared-source rules apply to it

### Requirement: Seam and shared file operations prefer library primitives

Tests SHALL use matching library primitives:
`fun_filesystem_create_directory`/`remove_directory`/`list_directory`,
`fun_file_size`, `fun_file_exists`, `fun_filesystem_create_file`,
`fun_file_open`/`fun_write_memory_to_file`/`fun_read_file_in_memory`,
`fun_filesystem_walk_init`/`next`/`close`. `fun_filesystem_create_file`
is cross-platform (zero-length create/truncate); native non-truncating
create/delete and non-empty fixture seams are seam-only, like symlink/FIFO,
ACL/ownership, metadata.

#### Scenario: Library operations use library primitives

- **WHEN** a test creates/removes/lists a directory, checks existence or size, reads/writes a whole file, or walks a tree using an implemented semantic-matching primitive
- **THEN** it calls the corresponding `fun_filesystem_*`, `fun_file_*`, `fun_write_memory_to_file` or `fun_filesystem_walk_*` primitive rather than `CreateDirectoryA`/`RemoveDirectoryA`/`stat`/`opendir`/`readdir`/`FindFirstFileA`/`GetFileAttributesA`

#### Scenario: Native-only operations remain in seam units

- **WHEN** a test must create a fixture without truncating an existing file (`open`/`CreateFile` non-truncating), delete a file (`unlink`/`DeleteFileA`), create a symlink or FIFO, set ACL/ownership/permissions, or inspect metadata not exposed by the library
- **THEN** that operation is implemented in a platform seam unit using native OS APIs

#### Scenario: File creation uses library primitive

- **WHEN** a test creates or truncates a file to zero length using an implemented semantic-matching primitive
- **THEN** it calls `fun_filesystem_create_file` instead of a native `open`/`CreateFile` truncating create
- **AND** native content-writing fixture seams remain permitted for non-empty fixture data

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

### Requirement: Quote-normalized include classification

Includes SHALL be matched in `<...>` and `"..."` forms by normalized path:
trim, backslashes to `/`, collapse `.`/`..`, strip delimiters. Banned C stdlib
headers match only single-component or dot-relative paths (`"stdio.h"`,
`"../stdio.h"`, `"sys/../string.h"`); qualified paths such as
`fundamental/string/string.h` or `<sys/time.h>` do not match banned
`string.h`/`time.h`. Shared-forbidden OS headers match their exact normalized
entry (e.g. `sys/time.h`, `unistd.h`).

#### Scenario: Quoted and angle banned headers match equally

- **WHEN** a suite-built source includes `"stdio.h"` or `<stdio.h>`, `"string.h"` or `<string.h>`, `"math.h"` or `<math.h>`
- **THEN** both forms trigger the banned-header rule

#### Scenario: Relative-path banned headers match, project paths do not

- **WHEN** a shared source includes `"../stdio.h"`, `"./unistd.h"` or `"sys/../string.h"`
- **THEN** the normalized path matches the banned or shared-forbidden rule and is rejected
- **AND** in a seam unit `"./unistd.h"` is allowed as a native OS header (not one of the seven banned headers)
- **AND** when a source includes `"fundamental/string/string.h"`, `"fundamental/math/math.h"` or `"fundamental/process/process.h"` those project paths resolve under `include/` and are allowed

#### Scenario: Qualified OS paths are not banned-header matches

- **WHEN** a seam unit includes `<sys/time.h>` or `<sys/stat.h>`
- **THEN** the qualified paths do not match banned `time.h` or `stat.h` and are allowed as native OS headers
- **AND** `"../time.h"` or `"../stdio.h"` in a seam still triggers the banned-header rule

#### Scenario: Quoted shared-forbidden OS header matches

- **WHEN** a shared source includes `"windows.h"`, `"unistd.h"`, `"errno.h"` or `"sys/time.h"`
- **THEN** the include triggers the shared-forbidden-header rule

#### Scenario: Public header under include/ is not treated as arch

- **WHEN** a shared source includes `"fundamental/arch/tls.h"`
- **THEN** it resolves under `include/fundamental/` and is allowed

### Requirement: Quoted include resolution and unknown-header rejection

Shared quoted includes SHALL resolve after normalization to an existing file
under the scan root in `include/fundamental/`, `src/` or `tests/`, or be
rejected as `shared-unresolved-include`; this rejects unlisted standard quoted
headers such as `"stdarg.h"`, `"limits.h"`, `"float.h"`, `"wchar.h"` and
missing `"nonexistent/foo.h"`. Shared absolute/outside-scan-root includes are
rejected as `shared-outside-root-include`. Seam quoted headers are allowed
except the seven banned headers.

#### Scenario: Unknown quoted headers in shared sources are rejected

- **WHEN** a shared source includes `"stdarg.h"`, `"limits.h"`, `"float.h"`, `"wchar.h"` or `"nonexistent/foo.h"`
- **THEN** the gate reports `shared-unresolved-include` and exits non-zero

#### Scenario: Existing project quoted headers resolve in allowed roots

- **WHEN** a shared source includes `"fundamental/string/string.h"`, `"file_fixture.h"`, `"../file_fixture.h"` or `"../../src/config/configInternal.h"` resolving under `include/fundamental/`, `tests/` or `src/`
- **THEN** the include resolves to an existing allowed-root project file and is accepted

#### Scenario: Absolute and outside-root shared includes are rejected

- **WHEN** a shared source includes an absolute path such as `/usr/include/stdio.h` or `C:\x\foo.h`, or a relative include that resolves outside the scan root
- **THEN** the gate reports `shared-outside-root-include` and exits non-zero

#### Scenario: Seam quoted headers follow the seam allowance

- **WHEN** a seam unit includes `"windows.h"`, `"unistd.h"` or `"fundamental/string/string.h"`
- **THEN** the quoted header is allowed as a native OS or project header
- **AND** when a seam unit includes `"../stdio.h"` or `"../string.h"` the banned-header rule rejects it

### Requirement: Arch include resolution and build-script include paths

Shared quoted includes SHALL be classified as arch (`shared-os-or-arch-header`)
when their normalized path contains an `arch` component, when resolution
relative to the including file or a suite build-script include directory under
the scan root yields a path under `<root>/arch/`, or when their basename
matches a `<root>/arch/` header index entry unless resolved under
`<root>/include/`.

#### Scenario: Arch header through suite -I is caught

- **WHEN** a shared source includes `"overflow_check.h"` and the suite's build script contains `-I ../../arch/file/linux-amd64`
- **THEN** the include resolves to an `arch/` header and triggers the arch-header rule

#### Scenario: Build-script include forms are parsed

- **WHEN** a suite build script uses `-I dir`, `-Idir`, `/I dir`, `/Idir`, `-I$PROJECT_ROOT/arch/...`, `-I${PROJECT_ROOT}/arch/...`, `-I%PROJECT_ROOT%\arch\...`, quoted directories, `SCRIPT_DIR`/`%SCRIPT_DIR%` or `%~dp0` forms
- **THEN** the gate resolves those known variables and literal relative paths to directories under the scan root and applies `-I` resolution
- **AND** unknown/unresolvable variables are ignored for `-I` resolution and the arch basename index still catches matching headers

### Requirement: Forbidden call and object token detection

Gates SHALL normalize CRLF/CR, join backslash-newline continuations, and run
one left-to-right lexical pass over comments, strings and char literals (with
escapes), handling boundaries correctly. They SHALL flag closed-table forbidden
calls followed by `(`, whole-word forbidden objects, shared `errno`, and shared
arch-layer symbols; seam-allowed calls (`rename`/`renameat`) pass in seams but
fail in shared code. Types like `FILE`/`time_t` are header-ban only;
aliases/casts are not reported.

#### Scenario: Comments and string literals do not trigger call rules

- **WHEN** `printf(`, `assert(` or `"strcmp("` appears only inside a comment or string/character literal
- **THEN** the gate does not report a forbidden call or object violation

#### Scenario: Lexical pass handles comment markers in literals and quotes in comments

- **WHEN** a string literal contains `"/home//user///documents"`, `<pem>`-style content contains `//oKCU` or `/*`, or a comment contains an unmatched quote followed by a forbidden call
- **THEN** the lexical pass keeps the literal or comment boundaries intact and reports only forbidden tokens in actual code

#### Scenario: Direct calls and objects from every header class are flagged

- **WHEN** a source calls `printf(`, `malloc(`, `strcmp(`, `sqrtf(`, `sqrtl(`, `swprintf(`, `wcscmp(`, `isdigit(` or `time(` directly in code
- **THEN** the gate reports the forbidden call token from the canonical table
- **AND** direct references to `assert`, `stdin`, `stdout`, `stderr`, `EOF`, `EXIT_SUCCESS`, `RAND_MAX`, `INFINITY` or `CLOCKS_PER_SEC` are reported as forbidden object tokens

#### Scenario: Shared-only errno token is classified by source kind

- **WHEN** a shared source references the `errno` token
- **THEN** the gate reports a shared forbidden object violation
- **AND** when a seam unit references `errno` for OS error mapping the gate accepts it

#### Scenario: Shared arch-layer symbol calls are flagged without banning public APIs

- **WHEN** a shared source declares `extern int fun_platform_get_executable_dir(...)` and calls `fun_platform_get_executable_dir(...)`, `fun_platform_env_lookup(...)` or another canonical shared-forbidden symbol
- **THEN** the gate reports `shared-forbidden-symbol` and exits non-zero
- **AND** calls to public platform APIs such as `fun_platform_get` or `fun_platform_to_string` are allowed

#### Scenario: Normalization edge cases are handled consistently

- **WHEN** a violation appears after a CRLF line ending, after a backslash-newline continuation, inside a macro definition, or adjacent to a comment
- **THEN** the gate reports the same rule as for the plain single-line form

#### Scenario: Obscured calls are a documented limitation

- **WHEN** a source calls a forbidden function through a function-pointer alias, a parenthesized cast `(printf)(...)` or a macro alias
- **THEN** the token scan does not report it, matching the documented limitation and the zero-finding parity fixtures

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

### Requirement: Deterministic gate findings output

Each gate SHALL emit one finding per unique `(path, rule)` pair: repeated
occurrences of the same rule in one file collapse to one entry, line numbers
are not printed or compared by the parity manifest, and distinct rules in one
file each get an entry. Findings SHALL be sorted byte-wise/ordinal ascending by
`/`-normalized scan-root-relative path then rule name on both platforms.

#### Scenario: Repeated rule occurrences collapse to one finding

- **WHEN** one file contains three `printf(` calls and one `malloc(` call
- **THEN** the gate reports one `path:forbidden-call` finding for that rule and one for the other rule, not four lines

#### Scenario: Findings sort identically on both platforms

- **WHEN** findings span paths differing in case and punctuation and multiple rules per file
- **THEN** both gates sort by ordinal byte comparison of path then rule, independent of locale/culture collation
- **AND** the output format is `<path>:<rule>` lines with no line numbers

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
