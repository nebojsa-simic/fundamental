# Design

## Context

See `proposal.md` for motivation. The current tree already has a
`test-stdlib-cleanup` spec and some test-only seams (`tests/file_fixture.h`
with `file_fixture_<platform>.c`, `tests/network_peer.h` with
`test_peer_<platform>.c`, and `tests/fileHandle/test_platform.h` with
`platform_<platform>.c`), but the test tree is not clean and has no automated
gate.

Baseline scan at the change base (tracked files under `tests/`):

- 122 tracked `.c`/`.h` files; 120 scanned after excluding the two host-only
  math tools (`tests/math/tools/generate_golden.c`,
  `tests/math/debug_q8.c`).
- 43 tracked files include one of the seven banned C stdlib headers; 41 of
  them are in the scanned set (26 shared, 15 seam) and 2 are exempt. Deleting
  `tests/thread-pool/reproduce_race.c` removes one scanned hit.
- 4 shared files also include `<errno.h>` (`fileAppendRing`, `fileRead`,
  `fileWrite`, `file_permission`), and 3 seam files include it (2 config
  fixtures and `file_fixture_linux-amd64.c`).
- 4 shared files contain `_WIN32` preprocessor conditionals
  (`network-server`, `process`, `sync`, `thread-pool`).
- Shared sources contain OS/arch headers beyond the banned set: `archive`
  (`windows.h`), `error` (`sys/stat.h`), `file_exists` (`sys/stat.h`),
  `fileRead`/`fileWrite`/`fileAppendRing` (POSIX and Windows headers, `errno.h`,
  `fileRead` also `ring_shared.h`), `file_page_size` (arch `page_size.h`),
  `file_permission` (POSIX headers and `errno.h`), `filesystem`
  (`sys/stat.h`, `dirent.h`, `unistd.h`), `network-server`/`sync`/`thread-pool`
  (`windows.h`/`pthread.h`/`time.h`), and `file_overflow` includes
  `"overflow_check.h"` resolved through `-I ../../arch/file/linux-amd64`.
- Call-only violations not visible from headers: `tests/file_notification/test.c`
  and `tests/file_overflow/test.c` define `ASSERT_*` macros using `assert(...)`
  without including `<assert.h>`.
- `tests/freestanding/test.c` includes `"fundamental/arch/tls.h"`, which is a
  public header under `include/fundamental/`, not an `arch/` implementation
  header.

The string module has no hex decoder, so `tests/tls/test_tls.c` uses `sscanf`
in a local `unhex()` helper. `tests/thread-pool/reproduce_race.c` is an
orphaned host diagnostic with two standalone build scripts (the Windows one
uses `cl`, not the repository's `gcc` build convention). Test binaries remain
hosted executables; this change is source-level.

Ratified clarifications from `thread.md` bind the design: the clarified shared
allow-list (including test helper and `src/` internal headers), seam allowance
for native OS file operations/thread-sleep scaffolding only where the library
has no primitive (library primitives used where they exist) with the banned C
stdlib set still unconditional, and parity fixture corpus files outside tracked
`.c`/`.h` extensions with line endings pinned in `.gitattributes`.

## Goals / Non-Goals

**Goals:**

- Every suite-built `.c`/`.h` under `tests/` uses library primitives instead of
  C stdlib helper headers, calls, macros and objects.
- Shared test sources are platform-neutral; platform-specific test code lives
  only in seam units and is limited to the inherently OS-specific cases.
- The string module provides `fun_string_from_hex`, covered by unit tests and
  used by the TLS tests.
- One canonical rule table drives both platform gates, with checked-in parity
  fixtures; both test runners run the gate before the suite phase.
- `AGENTS.md` documents the policy, seam rules, exemptions and gate commands.

**Non-Goals:**

- No full `-nostdlib` or freestanding linkage for test binaries.
- Host-only math tools stay exempt and keep their C stdlib usage.
- No rewriting of existing white-box tests merely to drop repository-local
  test helper or library-internal `src/` headers.
- No change to test runner suite discovery, concurrency, summary format or
  exit-status rules when the gate passes.

## Decisions

### Policy scan set and seam classification

The gates recursively walk the filesystem under `<scan-root>/tests/` for every
regular `.c` and `.h` file, independent of ignore rules: the walk SHALL NOT use
`git ls-files`, `git grep`, `rg` default ignore handling, or any VCS ignore
consultation, so ignored-looking names such as `tests/thread-pool/reproduce_race.c`
or `tests/trace/diag_foo.c` are still scanned. The two explicit host-only
exemptions (`tests/math/tools/generate_golden.c`, `tests/math/debug_q8.c`) are
skipped. Classification is by filename only: a scanned file is a platform seam
unit when its basename contains the exact substring `_linux` or `_windows`
(case-sensitive), including `.h` files (`helper_linux-amd64.h`, `test_windows.c`,
`file_fixture_windows-amd64.c`). Every other scanned file, including
`platform_tests.h` and `test_config.c`, is a shared source.

Alternatives considered: parsing build scripts for compiled filenames was
rejected because headers are not listed there and transitive includes would be
missed; using `git ls-files` or ignore-aware directory-grep tools was rejected
for the gate because a newly added untracked or gitignored test source should
fail immediately; a directory-based rule was rejected in favor of the simple
basename tag rule.

### Shared source allow-list (clarified)

Shared sources may include only:

- fundamental library headers (`fundamental/...`, resolving under `include/`),
- repository-local test helper headers (for example `test_harness.h`,
  `../file_fixture.h`, `error_map_tests.h`, `fixtures.h`,
  `test_gguf_suites.h`, `test_data/*.h`),
- library-internal project headers under `src/` (the existing white-box config,
  compression and gguf tests rely on these), and
- `<stdint.h>`, `<stddef.h>` and `<stdbool.h>`.

All project headers (fundamental, test helper and `src/` internal) SHALL be
included in quoted `"..."` form; only the three allowed standard headers may
use angle `<...>` form. Thus `#include <fundamental/string/string.h>` is a
`shared-forbidden-header` violation while
`#include "fundamental/string/string.h"` is accepted.

This is the clarified allow-list directed by the orchestrator: repository-local
and `src/` project headers are allowed; OS/arch headers and platform conditionals
are not. Existing white-box tests are not rewritten merely to drop internal
headers.

Shared sources reject:

- any angle-bracket include other than `stdint.h`, `stddef.h`, `stdbool.h`,
- any quoted include matching a banned C stdlib header or a shared-forbidden
  header from the canonical table (exact list below), in either quote form,
- any quoted include resolving to an `arch/` implementation header, and
- preprocessor conditionals (`#if`, `#ifdef`, `#ifndef`, `#elif`) mentioning
  any platform macro in the canonical table (exact list below). A platform macro
  name in ordinary code, comments or strings outside a preprocessor conditional
  is not a violation.

`shared_forbidden_header` exact list:

`errno.h`, `windows.h`, `windowsx.h`, `winsock2.h`, `ws2tcpip.h`, `aclapi.h`,
`accctrl.h`, `unistd.h`, `fcntl.h`, `dirent.h`, `pthread.h`, `arpa/inet.h`,
`netinet/in.h`, `sys/stat.h`, `sys/types.h`, `sys/select.h`, `sys/socket.h`,
`sys/time.h`, `sys/wait.h`, `process.h`, `io.h`, `direct.h`.

`platform_macro` exact list:
`_WIN32`, `_WIN64`, `WIN32`, `WIN64`, `__linux__`, `__unix__`, `__unix`,
`unix`, `linux`, `__APPLE__`, `__MACH__`, `_MSC_VER`, `__MINGW32__`,
`__MINGW64__`.

Angle includes are rejected by the allow-list even if a platform header is not
in `shared_forbidden_header`; the fixed list exists so quoted OS headers are
classified deterministically.

### Seam unit rules (unconditional ban, ratified allowance)

All seven banned C stdlib headers and every forbidden call, macro and object
token are forbidden unconditionally in seam units too; there is no "where a
library primitive can replace them" qualifier. As ratified in `thread.md`,
seam units may use native OS headers and call native OS APIs for inherently
OS-specific test scaffolding and operations the library does not provide
(open-ended catch-all; the list is not a closed whitelist):

- environment access (`SetEnvironmentVariableA`, `GetEnvironmentVariableA`),
- process setup (`fork`/`execve`/`waitpid` re-exec in env-fallback tests),
- current-directory changes (`chdir`/`SetCurrentDirectoryA`),
- temp paths/names (`GetTempPathA`/`GetTempFileNameA`),
- file moves/renames (`rename`/`renameat` on POSIX since `<stdio.h>` declares
  them and no library rename/move primitive exists; `MoveFileA`/`MoveFileExA`
  on Windows),
- named pipes/FIFOs/symlinks,
- ACL/ownership/permissions (`chmod`/`chown`, Windows ACL APIs),
- file deletion (`unlink`/`DeleteFileA`) and native non-truncating file
  create/stat/listing where no semantic library equivalent exists,
- metadata/stat/listing details not exposed by the library primitives (for
  example permission bits, ownership, file type, symlink target or mtime),
- platform error mapping (including native `errno`/`<errno.h>` in seams),
- page size,
- raw socket/thread test peer,
- test-only OS thread/sleep scaffolding where the library has no primitive
  (the timing module has only `fun_timing_now_ns`/`fun_timing_now_unix`, no
  sleep or raw thread-creation primitive; native `Sleep`/`usleep`/thread
  primitives cover the peer, network-server, sync, thread-pool and process
  test harnesses).

Where the library provides an implemented primitive matching the test's
required semantics on the platform, tests SHALL use it instead of the native
call. Verified public primitives to use are:

- `fun_filesystem_create_directory`, `fun_filesystem_remove_directory`,
  `fun_filesystem_list_directory` (directory operations),
- `fun_file_size`, `fun_file_exists` (existence/size),
- `fun_file_open` + `fun_file_write_at`/`fun_file_read_whole`, and
  `fun_write_memory_to_file`/`fun_read_file_in_memory` (whole-file I/O),
- `fun_filesystem_walk_init`/`fun_filesystem_walk_next`/
  `fun_filesystem_walk_close` (tree walk),
- `fun_filesystem_get_working_directory`.

`fun_filesystem_create_file` is **not** required and must not be substituted
for fixture creation: `src/filesystem/file_create.c` has no Linux backend
(`arch/filesystem/linux-amd64/file_create.c` absent, so Linux linking fails),
and the Windows backend opens with `CREATE_ALWAYS`, truncating existing files
and violating `tests/file_fixture.h`'s non-truncating contract. Non-truncating
fixture create (`open` with `O_CREAT` without `O_TRUNC`, `CreateFileA` with
`OPEN_ALWAYS`/`CREATE_NEW` without `TRUNCATE`) and file deletion therefore
remain native seam operations in `tests/file_fixture_*`, config/gguf fixture
helpers, etc. `CreateDirectoryA`/`RemoveDirectoryA`/`FindFirstFileA`/
`GetFileAttributesA`/`opendir`/`readdir`/`stat` are not allowed as substitutes
for the implemented library operations above; `unlink`/`DeleteFileA`,
`symlink`/`mkfifo`, ACL/ownership calls, env/process/cwd/temp/rename/named-pipe
calls (including seam-only POSIX `rename`/`renameat`, shared forbidden) and
unexposed metadata remain allowed native seam cases. The
shared-vs-seam boundary is documented and reviewed, while the banned C stdlib
list is enforced mechanically in every scanned file.

Extraction also covers shared `tests/config/test_config.c` (file deletion and
fixture setup plus arch-layer executable-dir lookup via a config seam hook) and
`tests/gguf/test_gguf_malformed.c` (temp fixture create/delete helper), in
addition to the suites listed in task 2.3.

### Canonical rule table

`scripts/test-stdlib-policy.txt` is the single source of rule data for both
gates. Format is line-oriented, `#` comments allowed, one `key=value` per line;
both scripts parse the same keys and reject unknown keys. Both parsers strip a
trailing `\r` and surrounding ASCII whitespace from each key and value and skip
blank/`#` lines, so a CRLF copy of the table parses identically. The tracked
canonical table is pinned to LF in `.gitattributes`
(`scripts/test-stdlib-policy.txt text eol=lf`). Rule data:

```text
exempt_file=tests/math/tools/generate_golden.c
exempt_file=tests/math/debug_q8.c
banned_c_header=assert.h
banned_c_header=ctype.h
banned_c_header=math.h
banned_c_header=stdio.h
banned_c_header=stdlib.h
banned_c_header=string.h
banned_c_header=time.h
allowed_std_header=stdbool.h
allowed_std_header=stddef.h
allowed_std_header=stdint.h
shared_forbidden_header=<the exact list above>
shared_forbidden_header=...
platform_macro=<the exact list above>
platform_macro=...
forbidden_call=<the exact list below>
forbidden_call=...
forbidden_object=<the exact list below>
forbidden_object=...
shared_forbidden_object=errno
shared_forbidden_symbol=<the exact list below>
shared_forbidden_symbol=...
seam_allowed_call=rename
seam_allowed_call=renameat
```

Exact `forbidden_call` list (functions and function-like macros; matched as a
whole identifier followed by `(` after normalization):

- `<stdio.h>`: `clearerr`, `fclose`, `feof`, `ferror`, `fflush`, `fgetc`,
  `fgetpos`, `fgets`, `fopen`, `fprintf`, `fputc`, `fputs`, `fread`, `freopen`,
  `fscanf`, `fseek`, `fsetpos`, `ftell`, `fwrite`, `getc`, `getchar`, `perror`,
  `printf`, `putc`, `putchar`, `puts`, `remove`, `rewind`, `scanf`,
  `setbuf`, `setvbuf`, `snprintf`, `sprintf`, `sscanf`, `tmpfile`, `tmpnam`,
  `ungetc`, `vfprintf`, `vfscanf`, `vprintf`, `vscanf`, `vsnprintf`,
  `vsprintf`, `vsscanf`, `fileno`, `fdopen`, `popen`, `pclose`, `getline`,
  `dprintf`, `vdprintf`, `asprintf`, `vasprintf`, `fgetwc`, `fgetws`,
  `fputwc`, `fputws`, `fwprintf`, `fwscanf`, `getwc`, `getwchar`, `putwc`,
  `putwchar`, `swprintf`, `swscanf`, `ungetwc`, `vfwprintf`, `vfwscanf`,
  `vswprintf`, `vswscanf`, `vwprintf`, `vwscanf`, `wprintf`, `wscanf`,
  `fwide`.
- `<stdlib.h>`: `abort`, `abs`, `aligned_alloc`, `atexit`, `atof`, `atoi`,
  `atol`, `atoll`, `at_quick_exit`, `bsearch`, `calloc`, `div`, `exit`, `free`,
  `getenv`, `labs`, `ldiv`, `llabs`, `lldiv`, `malloc`, `mblen`, `mbstowcs`,
  `mbtowc`, `qsort`, `quick_exit`, `rand`, `realloc`, `srand`, `strtod`,
  `strtof`, `strtol`, `strtold`, `strtoll`, `strtoul`, `strtoull`, `system`,
  `wcstod`, `wcstof`, `wcstol`, `wcstold`, `wcstoll`, `wcstoul`, `wcstoull`,
  `wcstombs`, `wctomb`, `_Exit`.
- `<string.h>`: `memchr`, `memcmp`, `memcpy`, `memmove`, `memset`, `strcat`,
  `strchr`, `strcmp`, `strcoll`, `strcpy`, `strcspn`, `strerror`, `strlen`,
  `strncat`, `strncmp`, `strncpy`, `strpbrk`, `strrchr`, `strspn`, `strstr`,
  `strtok`, `strxfrm`, `strdup`, `strndup`, `strnlen`, `strtok_r`,
  `strerror_r`, `strcasecmp`, `strncasecmp`, `wcscat`, `wcschr`, `wcscmp`,
  `wcscoll`, `wcscpy`, `wcscspn`, `wcslen`, `wcsncat`, `wcsncmp`, `wcsncpy`,
  `wcspbrk`, `wcsrchr`, `wcsspn`, `wcsstr`, `wcstok`, `wcsxfrm`, `wcsdup`,
  `wcsnlen`, `wmemchr`, `wmemcmp`, `wmemcpy`, `wmemmove`, `wmemset`,
  `mbrlen`, `mbrtowc`, `mbsinit`, `mbsrtowcs`, `wcrtomb`, `wcsrtombs`.
- `<assert.h>`: `assert` (also listed as a forbidden object so bare or
  macro-definition uses are caught; whole-word matching reports it once).
- `<math.h>`: base names `acos`, `asin`, `atan`, `atan2`, `cbrt`, `ceil`,
  `copysign`, `cos`, `cosh`, `erf`, `erfc`, `exp`, `exp2`, `expm1`, `fabs`,
  `fdim`, `floor`, `fma`, `fmax`, `fmin`, `fmod`, `frexp`, `hypot`, `ilogb`,
  `ldexp`, `lgamma`, `llrint`, `llround`, `log`, `log10`, `log1p`, `log2`,
  `logb`, `lrint`, `lround`, `modf`, `nan`, `nearbyint`, `nextafter`,
  `nexttoward`, `pow`, `remainder`, `remquo`, `rint`, `round`, `scalbln`,
  `scalbn`, `sin`, `sinh`, `sqrt`, `tan`, `tanh`, `tgamma`, `trunc`, and the
  type-generic macros `isnan`, `isinf`, `isfinite`, `isnormal`, `signbit`,
  `fpclassify`, `isgreater`, `isgreaterequal`, `isless`, `islessequal`,
  `islessgreater`, `isunordered`; every base function is also listed with both
  its `f` and `l` suffix variants in the canonical table (e.g. `sqrtf`,
  `sqrtl`, `fabsf`, `fabsl`, `powf`, `powl`, `sinf`, `sinl`, `cosf`, `cosl`,
  `logf`, `logl`, `expf`, `expl`, `fmodf`, `fmodl`).
- `<ctype.h>`: `isalnum`, `isalpha`, `isblank`, `iscntrl`, `isdigit`,
  `isgraph`, `islower`, `isprint`, `ispunct`, `isspace`, `isupper`, `isxdigit`,
  `tolower`, `toupper`.
- `<time.h>`: `clock`, `difftime`, `mktime`, `time`, `strftime`, `wcsftime`,
  `gmtime`, `localtime`, `nanosleep`, `clock_gettime`, `clock_settime`,
  `clock_nanosleep`, `timespec_get`, `ctime`, `asctime`, `gmtime_r`,
  `localtime_r`, `tzset`.

Type names such as `FILE`, `time_t`, `clock_t`, `div_t`, `wint_t` and
`mbstate_t` are not call/object tokens; they are covered by the header include
ban and its path/unknown-header rules, not by the token scan. The gate's
forbidden-token check is exactly the canonical table entries.

Exact `forbidden_object` list (whole-word identifier token in code):

- `<stdio.h>`: `stdin`, `stdout`, `stderr`, `EOF`, `BUFSIZ`, `FILENAME_MAX`,
  `FOPEN_MAX`, `L_tmpnam`, `SEEK_CUR`, `SEEK_END`, `SEEK_SET`, `TMP_MAX`,
  `_IOFBF`, `_IOLBF`, `_IONBF`.
- `<stdlib.h>`: `EXIT_SUCCESS`, `EXIT_FAILURE`, `RAND_MAX`, `MB_CUR_MAX`.
- `<assert.h>`: `assert`.
- `<math.h>`: `HUGE_VAL`, `HUGE_VALF`, `HUGE_VALL`, `INFINITY`, `NAN`,
  `FP_NAN`, `FP_INFINITE`, `FP_ZERO`, `FP_SUBNORMAL`, `FP_NORMAL`,
  `math_errhandling`, `MATH_ERRNO`, `MATH_ERREXCEPT`, `M_E`, `M_LOG2E`,
  `M_LOG10E`, `M_LN2`, `M_LN10`, `M_PI`, `M_PI_2`, `M_PI_4`, `M_1_PI`,
  `M_2_PI`, `M_2_SQRTPI`, `M_SQRT2`, `M_SQRT1_2`.
- `<time.h>`: `CLOCKS_PER_SEC`, `TIME_UTC`.

`shared_forbidden_object` exact list: `errno` (shared sources only; seams may
use `errno`/`errno.h` for OS error mapping).

`seam_allowed_call` exact list: `rename`, `renameat`. These POSIX rename calls
are declared by `<stdio.h>` but no library rename/move primitive exists, and
retained seam `tests/fileHandle/platform_linux-amd64.c` uses
`rename(path, renamed_path)` for `test_platform_rename_while_open`. The token
scanner treats a `seam_allowed_call` identifier as permitted in seam units and
as `forbidden-call` in shared sources (like other banned calls; it is not
required to appear in `forbidden_call`). Windows `MoveFileA`/`MoveFileExA` are
native OS APIs in seam units and are already allowed; neither `rename` nor
`MoveFile*` is allowed in shared sources.

`shared_forbidden_symbol` exact list (arch-layer internal symbols that shared
sources SHALL NOT call/reference even via hand-written `extern`, matched as
whole-word identifiers in shared code after lexical stripping; public platform
APIs in `<fundamental/platform/platform.h>` are not in this list):
`fun_platform_dir_close`, `fun_platform_dir_open`, `fun_platform_dir_read_entry`,
`fun_platform_directory_create`, `fun_platform_directory_exists`,
`fun_platform_directory_is_empty`, `fun_platform_directory_list`,
`fun_platform_directory_remove`, `fun_platform_env_lookup`,
`fun_platform_file_create`, `fun_platform_file_exists`,
`fun_platform_file_size`, `fun_platform_get_executable_dir`,
`fun_platform_get_working_directory`, `fun_platform_ini_change_stamp`,
`fun_platform_path_exists`, `fun_platform_path_separator`,
`fun_platform_arch`, `fun_platform_os`. The gate flags these in shared sources
with rule `shared-forbidden-symbol`; seams may call them normally. Public
platform APIs (`fun_platform_get`, `fun_platform_os_to_string`,
`fun_platform_arch_to_string`, `fun_platform_to_string`, and public startup
`fun_platform_init`) are not banned.

A token matching both call and object lists is reported once; precedence is
forbidden-call when followed by `(` then forbidden-object. Both gates read only
this file for rule data; the file itself is not scanned.

### Quote-normalized include classification and arch resolution

Include matching keys are defined unambiguously. For either `#include <...>` or
`#include "..."`, take the text between the delimiters, trim surrounding
whitespace, convert `\` to `/`, lexically collapse `.` and `..` path components
(preserving leading `..` segments). This produces the normalized include path.
Resolution search directories for a quoted include are, in order: the
including file's directory, each suite build-script include directory (parsed
from `tests/<suite>/build-*-amd64*.sh`/`.bat`, all rooted at the scan root),
then `<scan-root>/include` (the project include root). A candidate exists only
if it resolves to a regular file under the scan root.

Matching is path-aware and avoids basename collisions:

- **Project header resolution.** If a quoted include (after passing the
  outside-root, path-aware banned-header, shared-forbidden and arch checks)
  resolves to an existing file under `<scan-root>/include/fundamental/`,
  `<scan-root>/src/` or `<scan-root>/tests/`, it is an allowed project header.
  Thus `"fundamental/string/string.h"`, `"fundamental/math/math.h"` and
  `"fundamental/process/process.h"` have qualified project paths, do not match
  the single-component/dot-relative banned rule or exact shared-forbidden
  entry, and are allowed public headers even though their basenames collide
  with `string.h`, `math.h` and `process.h`. Local helper headers such as
  `"file_fixture.h"` resolve under `tests/` and are likewise allowed.
- **Banned C stdlib headers** (`banned_c_header`, both source kinds) match only
  when the normalized path is a single component (e.g. `stdio.h`, `string.h`)
  or a dot-relative path whose non-dot remainder is a single banned component
  (`"./stdio.h"` collapses to a single component, `"../stdio.h"` -> leading `..` plus
  `stdio.h`, `"sys/../string.h"` -> collapses to `string.h`). A qualified path
  with a real directory component (`sys/time.h`, `fundamental/string/string.h`)
  is not a banned-header match by itself. In seams, this allows `<sys/time.h>`
  (native OS header) while still rejecting `"../time.h"` and `<time.h>`.
- **Shared-forbidden OS headers** (`shared_forbidden_header`, shared sources
  only) match when the normalized path (after stripping any leading `./` or
  `../` dot components) equals a table entry case-insensitively, e.g.
  `windows.h`, `unistd.h`, `errno.h`, `sys/stat.h`, `sys/time.h`,
  `arpa/inet.h`, `pthread.h`. Thus `"../unistd.h"` and `"./sys/time.h"` match
  shared-forbidden entries, while project-qualified `fundamental/...` paths do
  not because project resolution runs first.
- **Shared angle includes** are allowed only when the normalized include text
  equals one of `allowed_std_header` (`stdint.h`, `stddef.h`, `stdbool.h`);
  every other shared angle include is rejected as `shared-forbidden-header`
  (so `<stdarg.h>`, `<limits.h>`, `<wchar.h>` are rejected).
- **Shared quoted include resolution** (see design requirement below): after
  absolute/outside-root, banned, shared-forbidden and arch checks, a shared
  quoted include must resolve to an existing file under
  `<scan-root>/include/fundamental/`, `<scan-root>/src/` or
  `<scan-root>/tests/`; otherwise it is rejected as
  `shared-unresolved-include`. This rejects `"stdarg.h"`, `"limits.h"`,
  `"float.h"`, `"wchar.h"`, `"stdio.h"` variants not already caught and
  `"nonexistent/foo.h"`.
- **Seam quoted headers**: seams allow native OS and project headers except
  the seven banned C stdlib headers matched by the path-aware rule above. Seam
  quoted headers do not require the shared allowed-root existence check
  (native OS headers like `"windows.h"` or `"unistd.h"` may be quoted), and
  `"fundamental/string/string.h"` is allowed as an existing project header.
- **Arch headers** (`shared-os-or-arch-header`, shared sources only): a shared
  quoted include is rejected when (1) its normalized path contains a component
  equal to `arch`, (2) resolving it against the including file directory or a
  suite build-script include directory yields a path under `<scan-root>/arch/`,
  or (3) its basename (lowercased) matches a header basename in the
  `<scan-root>/arch/` header index built by walking `<scan-root>/arch/` and the
  include does not resolve under `<scan-root>/include/`.
- **Absolute/outside-root**: shared includes that are absolute (`/...`,
  `X:/...`, `//server/...`) or whose normalized/resolved path escapes
  `<scan-root>` are rejected as `shared-outside-root-include`. Seams may quote
  native OS headers; the seven banned C stdlib headers are still matched by the
  path-aware rule.

Check precedence for shared includes: outside-root/absolute -> banned C
header -> shared-forbidden header -> arch -> allowed project resolution ->
`shared-unresolved-include`. Thus `"../stdio.h"` is `banned-header`, not
unresolved; `"fundamental/string/string.h"` is allowed project; `"stdarg.h"` is
`shared-unresolved-include`; `"overflow_check.h"` with
`-I ../../arch/file/linux-amd64` is `shared-os-or-arch-header`.

Suite build-script include directories are parsed from
`<scan-root>/tests/<suite>/build-*-amd64*.sh` and `.bat` files in these forms:
`-I dir`, `-Idir`, `/I dir`, `/Idir`, quoted `-I "dir"` / `-I 'dir'`, and
variable forms `-I$PROJECT_ROOT/arch/...`, `-I${PROJECT_ROOT}/arch/...`,
`-I%PROJECT_ROOT%\arch\...` (case-insensitive batch variable), `$SCRIPT_DIR`,
`${SCRIPT_DIR}`, `%SCRIPT_DIR%`, and `%~dp0`. Known variables resolve as:
`PROJECT_ROOT` = `<scan-root>`, `SCRIPT_DIR`/`%~dp0` = `<scan-root>/tests/<suite>`
(with trailing slash stripped from `%~dp0`); all relative to the scan root.
Unknown/unresolvable variables are ignored for `-I` resolution and the arch
basename index still applies. Build scripts may keep `-I arch/...` for
compiling library implementation units; only includes in scanned test sources
are classified.

`"overflow_check.h"` with `-I ../../arch/file/linux-amd64` is caught, as is a
direct `../../arch/...` include. `"fundamental/arch/tls.h"` resolves under
`include/fundamental/` and is allowed. `<sys/time.h>` in a seam resolves no
banned single-component header and is allowed native OS header use.

### Normalized call and object token detection

To keep the two gate implementations aligned, both run the same preprocessing
and lexical pass:

1. decode bytes (invalid UTF-8 bytes treated as bytes, no failure), normalize
   CRLF/CR to LF, and join backslash-newline continuations;
2. run one simultaneous left-to-right lexical pass with states CODE, LINE
   COMMENT, BLOCK COMMENT, STRING and CHAR. In CODE, `//` starts LINE COMMENT,
   `/*` starts BLOCK COMMENT, `"` starts STRING and `'` starts CHAR. Inside
   STRING/CHAR, backslash escapes the next byte and `//`/`/*` are literal bytes,
   not comment starts; inside comments, quotes are ordinary comment bytes and
   do not start literals. Comments are replaced by spaces (newlines preserved),
   literals are blanked (newlines preserved), and code bytes are kept;
3. tokenize the resulting CODE text and match whole-word `forbidden_call`
   identifiers when followed by optional whitespace and `(`, whole-word
   `forbidden_object` identifiers anywhere in code,
   `shared_forbidden_object` identifiers in shared sources only, and
   `shared_forbidden_symbol` identifiers in shared sources only.

A single simultaneous pass is required instead of sequential comment-then-
literal regex stripping: base-tree sources such as
`tests/path_type/test_path_conversion.c` (`"/home//user///documents"`) and
`tests/crypto/test_certs.h` (multiline PEM literals containing `//oKCU` or
`/*`) would otherwise be truncated or mis-scanned. Comments or literals
containing `printf(` do not trigger; code adjacent to a comment (for example
`printf/*x*/(`) normalizes to `printf(` and triggers; a violation after a CRLF
line ending or backslash-newline continuation triggers the same rule as the
single-line form.

Documented acceptance limitation: matching only `identifier(` after lexical
stripping **does not report** calls through function-pointer aliases,
parenthesized call casts such as `(printf)(...)`, or macro aliases that expand
to a forbidden call; parity fixtures for those forms expect zero findings.

Findings are deduplicated to one entry per `(path, rule)` pair: repeated
occurrences of the same rule in one file collapse to one finding, distinct
rules in the same file each produce a finding, line numbers are not printed or
compared, and outputs use `/`-normalized scan-root-relative paths. Sorting is
byte-wise/ordinal ascending by path then rule name, independent of locale
(compare UTF-8/code bytes in both implementations; never culture collation).
Failure output is sorted `<path>:<rule>` lines; success prints
`Test source policy check passed (<n> files audited)` and an empty scan prints
`No suite-built test source found to audit`. Rule names are `banned-header`,
`shared-forbidden-header`, `shared-os-or-arch-header`, `shared-unresolved-include`,
`shared-outside-root-include`, `shared-platform-conditional`, `forbidden-call`,
`forbidden-object`, `shared-forbidden-object`, `shared-forbidden-symbol`. Exit
status is 0 on success, 1 on violations/empty scan/parity mismatch.

### Gate implementations and parity fixtures

Two root scripts implement the same rules and read
`scripts/test-stdlib-policy.txt` (or an alternate table):

- `check-test-stdlib.sh` (POSIX shell, Linux/WSL/Git Bash), called by
  `run-tests-linux-amd64.sh`;
- `check-test-stdlib.ps1` (PowerShell 7, Windows), called by
  `run-tests-windows-amd64.ps1`.

Options for both gates (spellings mirror per platform):

- `--root <dir>` / `-Root <dir>`: scan root, defaulting to the repository root
  (the directory containing the gate script). `<dir>` resolves relative to the
  caller's current directory.
- `--rules <file>` / `-Rules <file>`: alternate canonical rule table,
  defaulting to `<repo-root>/scripts/test-stdlib-policy.txt`. `<file>` resolves
  relative to the caller's current directory. The override exists so rule-table
  behavior can be tested without modifying the canonical tracked file.
- `--parity [<cases-dir>]` / `-Parity [<cases-dir>]`: run the checked-in parity
  manifest using this gate's engine. `<cases-dir>` is optional and defaults to
  `scripts/test-stdlib-policy-cases/` under the repository root; a bare option
  or empty value selects the default. Parity mode always uses the repository
  canonical rule table; `--rules`/`-Rules` overrides apply only to standalone
  scans and are ignored in parity mode.

All rule inputs are rooted at the scan root: `tests/` is scanned under
`<root>/tests/` with an ignore-independent filesystem walk; exemptions in the
rule table are relative to `<root>`; `<root>/arch/` is walked for the arch
header index; suite build scripts are read from
`<root>/tests/<suite>/build-*-amd64*.sh`/`.bat` and their `-I`/`/I` directories
resolve relative to `<root>/tests/<suite>` and `<root>` using the forms listed
in "Quote-normalized include classification and arch resolution". The rule
table itself is repository-rooted unless overridden; it is never resolved
under the scan root.

#### Fixture corpus layout and manifest

Parity fixture payloads are tracked under `scripts/test-stdlib-policy-cases/`
with a `.fixture` suffix on every payload file, so they are not tracked `.c` or
`.h` files (the existing `format-gate` selects only `*.c`/`*.h`) and are never
rewritten by `check-format.sh`/`code-format.sh` or `check-format.bat`/
`code-format.bat`. No `format-gate` spec delta is required because the existing
format-gate selection rule already excludes them. `.gitattributes` gains
`scripts/test-stdlib-policy-cases/** -text` so CRLF, continuation and other
exact fixture bytes survive checkout unchanged on both platforms, and
`scripts/test-stdlib-policy.txt text eol=lf` so the canonical table is LF
everywhere (while both parsers tolerate CRLF copies).

Layout:

```text
scripts/test-stdlib-policy-cases/
  manifest.tsv
  cases/<case-id>/
    tests/<suite>/<name>.c.fixture
    tests/<suite>/build-linux-amd64.sh.fixture
    arch/<...>/<header>.h.fixture
    include/fundamental/string/string.h.fixture   # stub for passing includes
    src/config/configInternal.h.fixture            # stub for passing includes
    tests/helpers/file_fixture.h.fixture           # stub for passing includes
    ...
```

Passing cases that include project headers SHALL ship `.h.fixture` stub payloads
under the corresponding materialized allowed root (`include/fundamental/`,
`src/` or `tests/`) so the shared quoted-include resolver finds an existing
file under the temporary scan root; e.g. a case including
`"fundamental/string/string.h"`, `"fundamental/platform/platform.h"`,
`"../../src/config/configInternal.h"` or `"file_fixture.h"` carries matching
stubs. No real repository include tree is consulted for per-case scanning.

`manifest.tsv` is tab-separated with `#` comments and exactly three columns:
`case`, `expected_exit`, `expected_findings`. `expected_exit` is `0` or `1`.
`expected_findings` is `-` for no findings, `EMPTY_SCAN` for the empty-scan
diagnostic, or a semicolon-separated sorted list of `<path>:<rule>` entries
(paths relative to the scan root, `/` normalized, one entry per deduplicated
`(path, rule)`, sorted ordinal/byte-wise path then rule). Alternate rule tables
are exercised only through the CLI `--rules`/`-Rules` override, never a manifest
column; parity execution always uses the repository canonical table.
`--parity`/`-Parity` materializes each case as follows: create a fresh
temporary directory (per case), copy `cases/<case-id>/` into it, rename every
file by stripping its final `.fixture` suffix (directories unchanged), run the
gate's normal scan with that temporary directory as the scan root and the
canonical rules table, compare exit status and normalized sorted findings
against the manifest row, then delete the temporary directory. Each case is
therefore an isolated scan root; a failing case cannot leak findings into
another case, and relative `tests/`/`arch/`/exempt paths and `-I` build-script
paths all resolve inside that materialized root. The empty-scan case contains
only exempt `tests/math/tools/generate_golden.c.fixture` and
`tests/math/debug_q8.c.fixture` payloads so after materialization zero files
are audited and the empty-scan diagnostic is expected.

Fixture coverage (all failing cases expect non-zero; passing cases only use
allowed forms):

- Passing: valid shared source using fundamental headers including
  `"fundamental/string/string.h"`, `"fundamental/math/math.h"`,
  `"fundamental/process/process.h"`, `"fundamental/platform/platform.h"`,
  `"fundamental/arch/tls.h"`, `"fundamental/timing/timing.h"`,
  `"../../src/config/configInternal.h"`, local test helpers and the three
  allowed standard headers, all with matching stub payloads; public platform
  API calls such as `fun_platform_get`; seam units using allowed native OS
  headers/APIs (`windows.h`, `unistd.h`, `fcntl.h`, `sys/time.h`, `sys/stat.h`,
  `pthread.h`, sockets, env `SetEnvironmentVariableA`/`GetEnvironmentVariableA`,
  process `fork`/`execve`/`waitpid`, `chdir`/`SetCurrentDirectoryA`,
  `GetTempPathA`/`GetTempFileNameA`, `MoveFileA`/`MoveFileExA`,
  `CreateNamedPipeA`, seam-only POSIX `rename`/`renameat` (including
  `tests/fileHandle/platform_linux-amd64.c`), native non-truncating create
  (`open`/`CreateFileA` without truncate), deletion `unlink`/`DeleteFileA`,
  symlink/FIFO,
  ACL/ownership, metadata not exposed by library, `Sleep`/thread APIs);
  seam `"./unistd.h"`; `errno`/`errno.h` in a seam; banned names only in
  comments or strings including PEM/`//`/`/*` literals; platform macro text
  outside preprocessor conditions; exempt host tool paths skipped;
  `_linux`/`_windows` basename classification for `.c`/`.h` files;
  macro-definition/alias/cast cases matching documented limitations;
  ignored-looking filenames only when compliant.
- Failing: each of the seven banned headers in shared and seam, angle and
  quoted forms, plus relative-path forms (`"../stdio.h"`, shared
  `"./unistd.h"`, `"sys/../string.h"`, seam `"../time.h"`); shared
  `<errno.h>`/`"errno.h"`; shared OS headers angle/quoted including quoted
  `"stdarg.h"`, `"limits.h"`, `"float.h"`, `"wchar.h"` and
  `"nonexistent/foo.h"` as `shared-unresolved-include`; shared angle project
  header `<fundamental/string/string.h>`; direct arch quoted include and
  `"overflow_check.h"` with literal `-I ../../arch/file/linux-amd64` and
  variable/no-space forms `-I$PROJECT_ROOT/arch/...`,
  `-I%PROJECT_ROOT%\arch\...`; absolute/outside-root shared include; each
  fixed platform macro in `#if`/`#ifdef`/`#ifndef`/`#elif`; representative
  forbidden calls/objects from every banned header class including `sqrtf`,
  `sqrtl`, `fabsf`, `swprintf`, `wprintf`, `wcscmp` in shared and seam;
  shared `rename(`/`renameat(` as `forbidden-call`; shared
  `extern int fun_platform_get_executable_dir(...)` calls as
  `shared-forbidden-symbol`; forbidden call inside a string literal containing
  `//`/`/*` or PEM content (must be ignored) and actual code next to such
  literal (must be flagged); CRLF, backslash-newline continuation,
  `printf/*x*/(`, comment-adjacent and macro-definition violation cases;
  ignored-looking path `tests/thread-pool/reproduce_race.c`; empty scan.

A parity mismatch prints the case id, expected and actual exit/findings and
exits non-zero. Tasks verify both gates against the same manifest; verify CRLF
and alternate rule tables through the override option without touching the
canonical table; and verify `.gitattributes` pins `scripts/test-stdlib-policy.txt`
to LF and the fixture corpus to `-text`.

### Runner integration

Both runners invoke the gate at the start, before any suite build is launched.
The gate prints per-file violations; on a non-zero gate exit the runner prints
a policy-failure diagnostic and exits non-zero without entering the suite
phase. The existing "Runners execute every discovered suite" requirement is
modified to scope suite build/run to a passing gate and to state that a gate
failure skips all suite builds cleanly as a run-level policy failure. Treating
it as a failed pseudo-suite was rejected because it would change the fixed
`passed=<n> failed=<n> skipped=<n>` summary contract.

### `fun_string_from_hex` contract and implementation

Public declaration in `include/fundamental/string/string.h`:

```c
CanReturnError(size_t)
	fun_string_from_hex(String hex, uint8_t *output, size_t output_size);
```

Implemented in `src/string/stringConversion.c` using no allocation or C stdlib:

1. Reject `hex == NULL` or `output == NULL` with
   `ERROR_CODE_INVALID_ARGUMENT` and result value `0`.
2. Compute the input length; reject an odd length with
   `ERROR_CODE_INVALID_ARGUMENT` and value `0`.
3. Validate every character as `0-9`, `a-f` or `A-F` before writing; reject
   `0x`, whitespace, separators, signs and any other character with
   `ERROR_CODE_INVALID_ARGUMENT` and value `0`.
4. Compute `decoded = length / 2`; if `decoded > output_size`, return
   `ERROR_CODE_BUFFER_TOO_SMALL` with value `0` and write nothing.
5. Decode into `output` (two hex digits per byte, mixed case accepted) and
   return success with `.value == decoded`.

Empty input with a non-null output returns success and `.value == 0` without
modifying `output`. Binary output is exactly `decoded` bytes and not
NUL-terminated; `output_size` is bytes of output, not hex characters.
Validation before writing guarantees no partial output on any error. NULL input
and NULL output both map to `ERROR_CODE_INVALID_ARGUMENT`.

Unit cases go in `tests/stringConversion/test.c` (suite already builds
`stringConversion.c` on both platforms) covering mixed-case decode, empty
input, odd length, invalid digit, `0x` prefix, whitespace/separator, invalid
input after valid prefix leaving buffer byte-identical, insufficient buffer
leaving buffer byte-identical, and NULL input/output. The TLS test's `unhex()`
becomes a thin wrapper around `fun_string_from_hex`; `tests/tls/test_tls.c`
drops `<stdio.h>` and `<string.h>` and uses console, memory and string
primitives. Both TLS build scripts already compile `stringConversion.c`.

### Deleted thread-pool diagnostic

Delete `tests/thread-pool/reproduce_race.c`,
`tests/thread-pool/build-reproduce-linux-amd64.sh` and
`tests/thread-pool/build-reproduce-windows-amd64.bat`. No suite or runner
builds them; the thread-pool suite remains and is cleaned like other suites.

### Documentation

`AGENTS.md` gains a concise test source policy section: forbidden C stdlib
headers/calls/macros/objects, the clarified shared allow-list, seam rules and
allowed inherently OS-specific cases, the two host-only math exemptions, the
canonical rule table and parity fixtures, the gate commands
(`./check-test-stdlib.sh`, `check-test-stdlib.ps1`), how the runners invoke
them, the call-token limitation, and that this is source-level only (no full
`-nostdlib` test linkage).

## Risks / Trade-offs

- **Gate scripts drift** → One canonical rule table is consumed by both; a
  checked-in parity fixture manifest requires identical verdicts, paths and rule
  names from both gates; exact normalization steps and rule lists are in this
  design. Alternate tables are exercised through `--rules`/`-Rules` on
  temporary copies, never by mutating the canonical table.
- **Parity fixture bytes vs formatter/line endings** → Payload files use the
  `.fixture` suffix (not selected by the `*.c`/`*.h` format gate) and
  `.gitattributes` pins them with `-text`, so CRLF and unformatted fixture bytes
  survive checkout and format checks without special-casing the format gate.
- **Parity harness path roots** → Each manifest case materializes into its own
  temporary scan root; `tests/`, `arch/`, suite build scripts and exempt paths
  resolve under that root while the rule table stays repository-rooted unless
  overridden, so per-case results cannot leak across cases.
- **Normalization edge cases** → Both implementations follow the same five-step
  normalization; parity fixtures cover CRLF, continuations, comments next to
  code, escaped quotes and macro definitions.
- **Documented call-token limitation** → Function-pointer aliases, parenthesized
  casts and macro aliases can hide calls; accepted limitation recorded in spec,
  design and AGENTS.md, with direct calls and objects enforced.
- **Seam extraction changes test behavior** → Affected suites are named in
  tasks and built/run individually; QA exercises the full matrix on both
  platforms.
- **Shared allow-list allows repository-local and `src/` headers** → Test
  headers are scanned too; library-internal `src/` headers are library code
  governed by the library policy. Documented in spec and AGENTS.md.
- **Arch include via `-I`** → Both direct `arch/` includes and basename matches
  against the repository `arch/` header index plus build-script `-I`/`/I`
  resolution catch cases like `file_overflow`.
- **Golden test data headers** → `tests/math/test_data/*.h` remain in the scan
  set; keep them include-clean.
- **Deletion removes a diagnostic** → The diagnostic is not built by any suite;
  the thread-pool suite remains the supported check. Future race reproducers
  should live behind a suite build script.
