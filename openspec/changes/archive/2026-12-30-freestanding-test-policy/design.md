# Design

## Context

See `proposal.md` for motivation. The explore spike (settled decisions) proved
the hard freestanding policy is feasible on both platforms with no permanent
hosted test category:

- Windows: 50 real default build scripts + 2 math variant scripts; replay
  linked 47/50 suites once `memcpy`/`memset`/`memmove`/`memcmp` were supplied
  by a startup runtime object. Only `tests/fileRead`, `tests/fileWrite` and
  `tests/fileAppendRing` failed, on POSIX file calls in their Windows seams.
- Linux: 52 real default build scripts + 2 math variant scripts. The startup
  unit always references `fun_arch_set_envp`, so every Linux link needs
  `arch/config/linux-amd64/env.c`. With `env.c` + memory runtime 18 suites
  failed only in test seams on POSIX symbols; a ~340-line test-only raw-syscall
  unit made 57/57 invocations link.
- Entry points: 62 `main` files under `tests/`: 2 host-only math tools, 1
  unreferenced dead test, 59 suite-built entry files. 4 already define
  `cli_main`; `tests/startup/test.c` has both; 58 need conversion.

The 4 already-`cli_main` files are `tests/freestanding/test.c`,
`tests/stackprobe/test.c`, `tests/process/startup_argv_child_windows-amd64.c`
and `tests/startup/test.c` (the last only needs its hosted `main` removed).

## Goals / Non-Goals

**Goals:**

- Every suite and helper executable built from `tests/` is a freestanding
  `-nostdlib -ffreestanding` binary with `cli_main`, the platform arch startup
  unit, and only allowed OS imports/raw syscalls.
- No hosted test exception of any kind; host-only math tools live outside
  `tests/` with working relative paths; dead hosted source is removed.
- Policy gates enforce source entry points, bounded build-script grammar and
  linkage, and runners delete stale candidate outputs before build then
  PATH-audit fresh binaries without brittle tool queries.
- `AGENTS.md`, specs and QA guidance describe and enforce the new policy.

**Non-Goals:**

- No public library API or behavioral change; no production arch semantics
  change.
- No demo migration (already freestanding; startup intrinsics automatically
  help them).
- No hosted compatibility test category.
- No rewrite of runner discovery/concurrency/summary/exit-status semantics
  beyond the policy gate and binary audit.
- No unrelated build-script hygiene fixes.

## Decisions

### One change, internally phased

Use one OpenSpec change because partial conversion leaves mixed hosted and
freestanding suites and the hard gate cannot be enabled until all binaries
comply. Implement in sequenced phases/commits:

1. **Foundation** — startup memory intrinsics, deterministic intrinsic
   regression, Linux raw-syscall test unit, Linux page-size/filesystem seam
   updates, Windows 3 file-seam replacements.
2. **Entry points** — explicit `main` → `cli_main` conversion, startup wrapper
   removal, config helper signature updates, math tool relocation + path
   updates, dead test removal.
3. **Build scripts** — freestanding flags/startup/OS-link rules on all real
   suite scripts, math variants included, and normalization to the bounded
   build-script grammar.
4. **Gates and docs** — canonical rule table (distinct startup/env keys),
   source hosted-main rule, bounded build-script gate, parity fixtures
   (existing + new), PATH-only runner binary audit with pre-build cleanup,
   `AGENTS.md` and QA guidance.

### Entry-point conversion mechanism: explicit source conversion

Rename every suite/helper entry explicitly to
`int cli_main(int argc, const char **argv)` and add `(void)argc; (void)argv;`
where unused. Do not add a shared `test_entry.h` macro or `-Dmain=cli_main`.
Rationale: the arch startup declares `cli_main` with `const char **argv`; the
source gate and binary audit can see `cli_main` directly; 58 mechanical edits
are simpler than a macro layer that would need policy exceptions and hide the
entry from lexical checks. The spike's `-Dmain=cli_main` was a scratch replay
shortcut only, not production.

Special cases:

- `tests/startup/test.c`: remove the hosted `main` wrapper, keep existing
  `cli_main`.
- `tests/process/startup_argv_child_windows-amd64.c`: unchanged;
  `tests/process/argv_child.c` converted.
- `tests/config`: entry and all platform test hooks change from `char **argv`
  to `const char **argv` in `platform_tests.h` and implementations/callers;
  `fun_config_init` already takes `const char **`. Comments referring to
  `main()` may be updated to `cli_main()`.
- `tests/stackprobe/test_stack_probe_abi_windows.c`/shared stackprobe entry
  unchanged.
- Delete unreferenced `tests/hashmap/test_custom_types.c` (no build script
  compiles it; no suite coverage contract).
- Move tracked host-only tools and fix their path contracts:
  - `tests/math/tools/generate_golden.c` → `tools/math/generate_golden.c`.
    Change `#define OUTPUT_DIR "../test_data"` to
    `"../../tests/math/test_data"` and document that the tool is invoked from
    `tools/math/` (so the relative output target is
    `<repo>/tests/math/test_data`). Host compile check:
    `gcc -std=gnu17 -O2 tools/math/generate_golden.c -lm -o <temp>/generate_golden`
    (host-tool command; glibc ignores `_USE_MATH_DEFINES`, so gnu17 or
    equivalent `-D_DEFAULT_SOURCE` is required for `M_PI`);
    run it with cwd `tmp/tools/math` under a temp root that has
    `tmp/tests/math/test_data/`, request one deterministic generator (for
    example `sqrt`), and verify it writes
    `tmp/tests/math/test_data/sqrt_golden.h` with `sqrt_cases` without touching
    tracked files.
  - `tests/math/debug_q8.c` → `tools/math/debug_q8.c`. Change includes to
    `"../../tests/math/test_harness.h"` and
    `"../../tests/math/test_data/q8_dequant_f32_golden.h"` so they resolve
    from `tools/math/` without `-I tests/math`. Host compile/run check from the
    repo root (Linux host path; MinGW also accepts the CPU-feature unit):
    `gcc --std=c17 -I include tools/math/debug_q8.c src/math/math_scalar.c src/math/math_kernels.c src/math/math_init.c arch/math/linux-amd64/cpu_features.c arch/math/scalar/vector.c arch/math/scalar/vector_mxfp4.c -lm -o <temp>/debug_q8`
    (the two scalar vector units provide the `fun_math_*_cpu` kernels that
    `math_kernels.c` references). Run `<temp>/debug_q8` (no output and exit 0
    expected; it calls `fun_math_q8_dequant_row_f32` with golden cases).
  - Both tools remain host-only development tools outside `tests/`, are not
    suite sources, and are outside the gate's `tests/` scan. Remove the two
    `exempt_file` entries from the rule table and the `exempt_file` category;
    no test-source exemption remains. Explicit policy path is `tools/math/`,
    not an exemption under `tests/`.

### Memory intrinsics live in the arch startup units with deterministic acceptance

Add `memcpy`, `memset`, `memmove` and `memcmp` to
`arch/startup/windows-amd64/windows.c` and
`arch/startup/linux-amd64/linux.c`, alongside the existing stack-probe helper
and entry code. Every freestanding consumer already links the startup unit
(tests and demos), so no new source-list entry is needed in ~106 test build
scripts and demos gain intrinsics automatically. A separate runtime unit would
require adding it to every link and another gate marker.

Implementation requirements:

- Standard signatures (return destination/pointer, `memcmp` relation);
  `memmove` handles forward/backward overlap.
- Implement with volatile byte accesses or inline asm/loop primitives that
  GCC cannot turn into self-calls (`memcpy` calling `memcpy`). Verify with
  `nm` and `objdump -dr` on the compiled startup object at both `-Os` and
  `-O0`: the four symbols are defined (not undefined) and no relocations in
  their bodies target themselves or libc/libgcc.
- No libgcc/libc dependency; startup objects remain linked only in freestanding
  builds.

Deterministic acceptance test (all four symbols, no "compiler may emit"):

- Extend `tests/freestanding` (both platforms, its two build scripts already
  compile the freestanding runtime) with a small set of extern declarations
  using GCC asm labels in `tests/freestanding/test.c` (shared source; no
  platform conditionals, no banned identifier tokens):
  - `extern void *test_startup_memcpy(void *dst, const void *src, size_t n) __asm__("memcpy");`
  - `extern void *test_startup_memset(void *dst, int value, size_t n) __asm__("memset");`
  - `extern void *test_startup_memmove(void *dst, const void *src, size_t n) __asm__("memmove");`
  - `extern int test_startup_memcmp(const void *a, const void *b, size_t n) __asm__("memcmp");`
  The tokens in code are `test_startup_*` (not banned); the target symbol name
  is inside a string literal, which the policy lexical pass blanks, so the
  test source remains policy-clean and no exemption is added.
- The test calls all four wrappers directly with runtime/volatile sizes and
  checks results: `memset` fills a byte pattern; `memcpy` copies exact bytes;
  `memmove` preserves overlap for destination before and after source;
  `memcmp` returns 0 for equal ranges and `<0`/`>0` (not exact magnitude) for
  ordering. Because C ABI argument/return registers are generated by the
  compiler for these declarations, the calls match both Linux SysV and Windows
  x64 conventions automatically.
- Link failure if any startup symbol is absent; runtime failure if any
  implementation is wrong or self-recursing. Task verification also runs
  `nm` on the linked binaries (when available) to confirm all four defined
  symbols are present and `objdump -dr` on the startup objects at `-Os`/`-O0`
  to confirm no self-call relocations. This is measurable for all four symbols
  and does not depend on optimizer codegen for a loop.

### Linux `fun_arch_set_envp` resolution: link `env.c` in every test link

Keep the strong `extern fun_arch_set_envp` reference in
`arch/startup/linux-amd64/linux.c` (it passes `argv + argc + 1` before
`cli_main`) and require `arch/config/linux-amd64/env.c` in every Linux
freestanding test link. The build-script gate requires the distinct table key
for the env source, and the existing freestanding/stackprobe scripts already
follow it.

Why not make the reference weak: a weak reference would silently skip
environment capture and still be required by `arch/process/linux-amd64` and
config/env consumers; it would also make missing `env.c` a silent runtime
regression instead of a link error. The mechanical link rule is deterministic
and matches the spike.

### Test-only Linux raw-syscall support unit

Create `tests/test_sys_linux-amd64.c` (basename contains `_linux`, so source
classification is platform seam; lives under `tests/`, not vendored). It
supplies the closed POSIX symbol surface used by Linux test seams with raw
x86-64 syscalls, keeping seam edits minimal:

- files: `open`, `close`, `read`, `write`, `unlink`, `symlink`, `mkfifo`/mknod,
  `chmod`, `chown`, `access`, `mkdir`, `rmdir`, `rename`, `chdir`, `stat`,
  `lstat`, `readlink`, `mkdtemp`, plus `getpid`, `getuid`, `geteuid`, `getgid`;
- process: `fork`, `execve`, `waitpid` (wait4), `_exit`;
- errno: `__errno_location` returning a static `int` cell (seams may include
  `<errno.h>` as native OS header);
- threads: `pthread_create`, `pthread_join`, `pthread_detach` via raw
  `clone` + `futex` + per-thread TLS block/`CLONE_SETTLS` mirroring
  `arch/thread_pool/linux-amd64/thread_pool.c`; `usleep` via raw `nanosleep`
  with a hand-declared `timespec` layout (no `<time.h>`);
- directories: `opendir`, `readdir`, `closedir` via `O_DIRECTORY` +
  `getdents64` + `close`, using static storage (no `malloc`);
- sockets: `socket`, `bind`, `listen`, `accept`, `getsockname`, `setsockopt`,
  `recv`/`recvfrom`, `send`/`sendto`, `select`, byte-order helpers.

Source-policy constraints: the unit must avoid all seven banned C stdlib
headers (in particular never include `<stdlib.h>` or `<time.h>`); it may include
allowed native OS headers only for types/constants and must avoid banned
call/object tokens. `mkdtemp` is declared in the unit/seams, not from stdlib.
Because scripts preserve existing standards/feature flags, the unit must compile
under `--std=c17`, default `-std=gnu17`, `-std=gnu11` and the
`-D_POSIX_C_SOURCE=199309L`/`200809L` combinations actually used by its 18
consumers; its own declarations must not depend on feature-test macros to
expose types the scripts use.

Alternatives: explicit `test_sys_*` wrappers are cleaner in name but touch all
19 seam files and add more type plumbing; the spike verified the libc-compatible
shim links 57/57 and passes representative suites. The compatibility symbols
shadow libc names only inside freestanding test binaries, which never link
libc.

Seam-specific updates:

- `tests/file_page_size/test_page_size_seam_linux-amd64.c`: replace
  `sysconf(_SC_PAGESIZE)` with a raw `/proc/self/auxv` `AT_PAGESZ` parse
  (open/read/close through the support unit); the raw-syscall unit provides no
  `sysconf` symbol. The seam helper function `test_page_size_sysconf` may keep
  its name; the acceptance check is that the compiled seam object has no
  undefined/imported `sysconf` symbol (`nm -u` has no exact `sysconf` line).
- `tests/filesystem/test_filesystem_seam_linux-amd64.c`: replace
  `extern char **environ` with the startup-captured
  `fun_arch_get_envp()` (declared extern in the seam; provided by `env.c`
  linked in every Linux test).
- Linux build scripts of the 18 seam suites that need POSIX scaffolding add
  `tests/test_sys_linux-amd64.c`: `config`, `error`, `fileHandle`, `fileLock`,
  `file_concurrent`, `file_exists`, `fileRead`, `fileWrite`, `file_page_size`,
  `file_permission`, `filesystem`, `gguf`, `http`, `network`,
  `network-server`, `process`, `sync`, `thread-pool`. Missing the unit fails the
  link; no fallback. Every Linux link invocation (including helpers such as
  `tests/process` `argv_child`) includes startup + `env.c`; `argv_child` does
  not use POSIX seam symbols so it need not link the raw-syscall unit, while
  `tests/process` `test` does. Seam files are never under `arch/`, `src/` or
  `include/`; the sibling vendor scripts copy only
  `arch`, `src`, `include` and `.opencode/skills`, so `tests/` scaffolding is
  not shipped.

### Windows file seams: Win32 replacements

In `tests/fileRead/test_windows-amd64.c`,
`tests/fileWrite/test_windows-amd64.c` and
`tests/fileAppendRing/test_windows-amd64.c` replace the POSIX fixture helpers:

- create/write: `CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
  FILE_ATTRIBUTE_NORMAL, NULL)` + `WriteFile` + `CloseHandle`;
- delete: `DeleteFileA`, treating `ERROR_FILE_NOT_FOUND`/`ERROR_PATH_NOT_FOUND`
  as already gone;
- read-only: `SetFileAttributesA(path, FILE_ATTRIBUTE_READONLY)` and restore
  `FILE_ATTRIBUTE_NORMAL` for cleanup, preserving `fileWrite`'s read-only write
  rejection expectations;
- remove the POSIX includes (`<unistd.h>`, `<fcntl.h>`, `<sys/stat.h>`) where
  they only served these calls.

### Build scripts: 106 real scripts, 5 placeholders unchanged, bounded grammar

Update:

- Windows: 50 real default scripts + 2 math variants (`-avx2`, `-sse`). Keep
  the 5 Linux-only no-op placeholder `.bat` scripts unchanged
  (`file_concurrent`, `file_durability`, `file_notification`, `file_overflow`,
  `file_page_size`). Every compiler and link invocation adds `-ffreestanding`;
  every link adds `-nostdlib`, `-Wl,--subsystem,console`,
  `arch/startup/windows-amd64/windows.c`, and `-lkernel32` plus only existing
  allowed OS libs (`-ladvapi32`, `-lws2_32`, `-lmswsock` where already used).
  Helpers (`argv_child.exe`, `startup_argv_child.exe`) and multi-binary suites
  (`path_type`, `process`) follow the same rule. Math `-c` object compiles add
  `-ffreestanding`.
- Linux: 52 real default scripts + 2 math variants. Every invocation adds
  `-ffreestanding`; every link adds `-nostdlib`,
  `arch/startup/linux-amd64/linux.c` and `arch/config/linux-amd64/env.c`;
  remove `-lpthread`/`-pthread` and all `-l*` flags (`http`, `network`,
  `file_permission`, etc.). Add `tests/test_sys_linux-amd64.c` to the seam
  links of the 18 suites above (not to `tests/process` `argv_child` unless it
  uses seam symbols). Math `-c` objects add `-ffreestanding`.

Keep each script's existing optimization, warning, `-I`, define and `--std`
flags; do not force `--std=c17` where a script currently relies on gnu17,
because several Linux seams lack POSIX feature-macro declarations (the spike
noted implicit `readlink`/`lstat`/`symlink` declarations if c17 is forced).
`strip --strip-unneeded` stays; binary audit tolerates stripped symbol tables.
The optional ASan `CFLAGS_EXTRA`/`LDFLAGS_EXTRA` hook in
`tests/config/build-linux-amd64.sh` is removed because a hosted sanitizer
runtime cannot link under `-nostdlib`; no default build changes behavior.

All test build scripts must conform to the bounded build-script grammar below.
A migration task audits every script and normalizes any construct outside the
grammar (for example removing leftover `CFLAGS_EXTRA`/`LDFLAGS_EXTRA` uses or
unsupported command substitutions); the gate rejects remaining unsupported
constructs instead of ignoring them.

### Bounded build-script grammar (canonical policy-gate contract)

Both gates implement exactly this grammar for `.sh` and `.bat` files; anything
else relevant to a compiler invocation or assignment is reported as
`build-unsupported-construct`.

**Normalization (per file, before parsing):**

1. Normalize CRLF and lone CR to LF; invalid UTF-8 bytes stay bytes.
2. Shell (`.sh`):
   - Strip `#` comments when `#` starts a word outside single/double quotes,
     preserving newlines; remove backslash-newline line continuations outside
     single quotes. Join quoted strings that span lines (a newline inside
     single or double quotes is part of the string, not a line break).
   - A confined heredoc form is skipped: a line `cat > <target> << 'DELIM'` or
     `cat > <target> << DELIM` (quotes/whitespace allowed around `<<`) causes
     lines through the closing line equal to `DELIM` to be skipped as inert
     output (used by `tests/path_type` to generate its shell wrapper). Any
     other heredoc or here-string is unsupported.
3. Batch (`.bat`):
   - Strip lines whose first word (case-insensitive) is `REM` or `::`; strip
     a leading `@`; join `^`-continued physical lines by removing `^` and the
     newline (preserving intervening whitespace); other text is tokenized in
     order.
4. Split shell logical lines into top-level commands on `;`, `&&`, `||` only
   outside quotes/parameter expansion; batch logical lines are one command
   each. Statements that are not assignments and not compiler invocations
   (`echo`, `strip`, `cd`, `chmod`, `setlocal`, `if`, `exit`, `for`, etc.) are
   inert: variables set by them are not modeled and they are not scanned for
   grammar violations. Only assignments and compiler invocations are
   interpreted; unsupported syntax inside them is reported.

**Supported assignments (evaluated in script order; variables must be defined
before use; canonical root variables are always available):**

- Shell scalar `NAME=value`: value is concatenation of literals, single/double
  quoted segments, `$NAME`/`${NAME}` expansions, and backslash escapes.
  Unquoted scalar expansion word-splits on whitespace; quoted expansion stays
  one token. `NAME+=` and array scalar expansion are unsupported.
- Shell array `NAME=(word ...)`: opening `(` on the assignment line, items on
  the same or following lines through `)`, with quoting/expansions; expanded
  only as `"${NAME[@]}"`, `${NAME[@]}`, `${NAME[*]}`/`"${NAME[*]}"` producing
  one token per element. Command substitutions, globs, arithmetic expansion
  and other parameter modifiers are unsupported.
- Batch `set NAME=value` (case-insensitive variable names; quotes stripped for
  grouping): value may span `^` continuations and is expanded with recursive
  `%NAME%` substitution from earlier assignments; `%~dp0` and known root
  variables are builtins; undefined `%NAME%` in an assignment or invocation is
  unsupported; delayed expansion `!VAR!` is unsupported.
- Canonical root definitions are recognized without executing them, with
  deterministic trailing-separator semantics matching each script kind:
  - shell `SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"` (or
    `$0`) expands `$SCRIPT_DIR`/`${SCRIPT_DIR}` to `tests/<suite>` **without**
    a trailing slash (pwd output convention; shell scripts write
    `"$SCRIPT_DIR/test"` or `$SCRIPT_DIR/../..`);
  - shell `PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"` or
    `PROJECT_ROOT="$SCRIPT_DIR/../.."` is expanded textually and, after path
    normalization, denotes `<repo-root>` (no trailing slash);
  - shell `ROOT="$SCRIPT_DIR/../.."`/`PROJECT_ROOT=../..` are normal scalar
    assignments that normalize to `<repo-root>`;
  - batch `%~dp0` expands to `tests/<suite>/` **with** its trailing separator
    (cmd `%~dp0` convention); `set SCRIPT_DIR=%~dp0` stores that trailing
    separator, so `%SCRIPT_DIR%test.exe` expands to `tests/<suite>/test.exe`
    and `%SCRIPT_DIR%..\..\arch\...` expands to
    `tests/<suite>/../../arch/...` (normalizes to `arch/...`);
  - batch `set PROJECT_ROOT=%SCRIPT_DIR%..\..` expands to
    `tests/<suite>/../../` and normalizes to `<repo-root>`; when
    `PROJECT_ROOT`/`%PROJECT_ROOT%` is used as an unassigned builtin (parity
    fixtures) it denotes `<repo-root>` with no trailing slash, so
    `%PROJECT_ROOT%\arch\...` expands to `<repo-root>/arch/...`;
  - in both kinds, `$SCRIPT_DIR`/`${SCRIPT_DIR}`/`%SCRIPT_DIR%`/`%~dp0` map to
    `<suite-dir>` using the separator rule above; `PROJECT_ROOT`/
    `%PROJECT_ROOT%`/`$PROJECT_ROOT`/`$ROOT` map to `<repo-root>` after
    normalization; `BASH_SOURCE`/`$0` are only accepted inside the canonical
    `SCRIPT_DIR` form. Any other `$(...)`/backtick in an assignment or compiler
    invocation is unsupported; unknown `$VAR`/`${VAR}`/`%VAR%` is unsupported.

**Compiler invocation detection and tokenization:**

- A top-level command is a compiler invocation when its first expanded token
  (after quote removal) is `gcc` (literal `gcc`, `$CC`/`${CC}`, `%CC%`, quoted
  forms), where `CC` was assigned `gcc` or is the literal command. Commands
  invoking other programs are inert.
- Tokens are split on whitespace after quote removal/expansion; quotes group
  adjacent text into one token in both kinds. In a shell compiler invocation,
  redirection (`>`, `<`), pipes (`|`), background `&` (other than the top-level
  command separators above), globs, command substitutions/backticks, and
  unsupported parameter expansions are `build-unsupported-construct`. In a
  batch compiler invocation, `>`/`<`/`|`/`&` outside quotes and `!VAR!` are
  `build-unsupported-construct`. Assignments containing unsupported constructs
  are reported even if no compiler invocation follows; a script with zero
  compiler invocations produces no findings only when it also has no
  unsupported assignment/construct (canonical placeholder scripts contain only
  inert statements such as echo/exit).
- `-c` detection: a compiler invocation with an expanded token exactly `-c` is
  an object-only compile; one without `-c` is a linking invocation. A script
  can contain both (math variants); each invocation is checked separately.
- Flags/import tokens are matched as exact expanded tokens:
  `-ffreestanding`, `-nostdlib`, `-Wl,--subsystem,console`, `-c`, forbidden
  flags, and `-l<name>` (also `-l` followed by a separate `<name>` token; the
  name is tokenized without `-l`). Other compiler flags are uninterpreted.
- Required source tokens (startup/env) and path-bearing compiler tokens
  (including `-I`/`/I` include directories used by source-policy include
  resolution) are normalized textually as scan-root-anchored paths:
  - **Variable-expanded tokens** (any token containing `$SCRIPT_DIR`/
    `${SCRIPT_DIR}`/`%SCRIPT_DIR%`/`%~dp0`/`$PROJECT_ROOT`/`${PROJECT_ROOT}`/
    `%PROJECT_ROOT%`/`$ROOT`, or a script variable derived from them) are
    expanded to their scan-root-anchored canonical form
    (`<scan-root>/tests/<suite>` or `<scan-root>` with the separator rules
    above), `\` converted to `/`, `.`/`..` collapsed, and stripped to a
    scan-root-relative path. Examples: `$PROJECT_ROOT/arch/config/linux-amd64/env.c`
    → `arch/config/linux-amd64/env.c`; `$ROOT/arch/startup/linux-amd64/linux.c`
    → `arch/startup/linux-amd64/linux.c`; `$SCRIPT_DIR/../../arch/file/linux-amd64`
    → `arch/file/linux-amd64`; `%SCRIPT_DIR%..\..\arch\...` →
    `arch/...`; `%SCRIPT_DIR%test.c` → `tests/<suite>/test.c`.
  - **Raw relative tokens** with no root-variable expansion are resolved
    against `<scan-root>/tests/<suite>` (scripts run with suite dir as cwd),
    then `.`/`..` collapsed and stripped to a scan-root-relative path. Example:
    raw `../../arch/startup/linux-amd64/linux.c` → `arch/startup/linux-amd64/linux.c`.
  - The two rules are never applied twice: variable-expanded tokens are already
    scan-root-anchored and are **not** re-prefixed with `tests/<suite>`.
  - **No filesystem existence check is performed** (parity fixture roots omit
    `arch/` files; compilation/linking enforces actual existence). Absolute paths
    or paths escaping `<scan-root>` cannot match required source paths.

**Outcomes:**

- A script with zero compiler invocations and no unsupported assignment/
  construct is a no-op placeholder and produces no findings. A script with an
  unsupported assignment (for example `CMD=$(...)` or an undefined variable)
  reports `build-unsupported-construct` even when it has no compiler
  invocation.
- Findings emitted per rule: `build-unsupported-construct`,
  `build-missing-ffreestanding`, `build-missing-nostdlib`,
  `build-missing-startup-source`, `build-missing-env-source`,
  `build-missing-console-subsystem`, `build-forbidden-flag`,
  `build-forbidden-import-lib`.
- Rule mapping is deterministic from the table keys:
  `build_compile_required_flag=-ffreestanding` → every compiler invocation
  missing it reports `build-missing-ffreestanding`;
  `build_link_required_flag=-nostdlib` → linking invocations missing it report
  `build-missing-nostdlib`;
  `build_link_required_startup_source_windows=arch/startup/windows-amd64/windows.c`
  and `build_link_required_startup_source_linux=arch/startup/linux-amd64/linux.c`
  → missing report `build-missing-startup-source`;
  `build_link_required_env_source_linux=arch/config/linux-amd64/env.c` →
  missing report `build-missing-env-source`;
  `build_link_required_flag_windows=-Wl,--subsystem,console` → missing reports
  `build-missing-console-subsystem`;
  `build_forbidden_flag=<flag>` → presence reports `build-forbidden-flag`;
  `build_allowed_import_lib=<name>` → Linux `-l*` always and Windows `-l<name>`
  not in the list report `build-forbidden-import-lib`.

### Gate enforcement: extend the existing two gates

Continue using `check-test-stdlib.sh` and `check-test-stdlib.ps1` (same runner
preflight, same parity harness) as the unified test policy gate; do not add a
third script. They audit both `.c`/`.h` under `tests/` (all, no exemptions) and
`tests/*/build-*-amd64*.sh`/`.bat` per the bounded grammar.

**Canonical rule table** (`scripts/test-stdlib-policy.txt`, LF-pinned): remove
the `exempt_file` category/entries and add exact keys:

```text
hosted_entry_point=main
build_compile_required_flag=-ffreestanding
build_link_required_flag=-nostdlib
build_link_required_flag_windows=-Wl,--subsystem,console
build_link_required_startup_source_windows=arch/startup/windows-amd64/windows.c
build_link_required_startup_source_linux=arch/startup/linux-amd64/linux.c
build_link_required_env_source_linux=arch/config/linux-amd64/env.c
build_allowed_import_lib=kernel32
build_allowed_import_lib=advapi32
build_allowed_import_lib=ws2_32
build_allowed_import_lib=mswsock
build_forbidden_flag=-pthread
build_forbidden_flag=-static-libgcc
build_forbidden_flag=-shared-libgcc
build_forbidden_flag=-mwindows
build_forbidden_flag=-Wl,--subsystem,windows
```

Linux startup and env sources have distinct keys mapping to distinct rules
(`build-missing-startup-source` vs `build-missing-env-source`). Single-valued
keys (`hosted_entry_point`, `build_compile_required_flag`,
`build_link_required_flag`, `build_link_required_flag_windows`,
`build_link_required_startup_source_windows`,
`build_link_required_startup_source_linux`,
`build_link_required_env_source_linux`) SHALL appear at most once in a rule
table; list-valued categories (`build_allowed_import_lib`,
`build_forbidden_flag` and the existing repeated list categories) MAY repeat
and accumulate values. Both parsers reject a repeated single-valued key as a
rules-table error (non-zero exit, identical on both gates), accept repeated
list keys, remove `exempt_file`, reject unknown keys and tolerate CRLF/
whitespace identically.

**Source rule**: both gates report whole-word `main` followed by `(` in code in
any scanned `.c`/`.h` as `hosted-main`, using the existing comment/literal
lexical pass; comments and strings are ignored. `test_main` and `cli_main` do
not match. Hidden alias/cast limitations are the same documented limitation as
for forbidden calls. No file exemptions.

**Build-script rule**: parse per the bounded grammar above, apply the table
mappings, emit deduplicated ordinal-sorted `<path>:<rule>` findings shared with
source findings and the parity manifest. Success output:
`Test source policy check passed (<n> files audited, <m> build scripts audited)`;
empty source scan remains `No suite-built test source found to audit` and
non-zero (even if build scripts exist).

**Parity fixtures**: keep `.fixture` payloads and manifest; update *all*
existing fixtures invalidated by the new rules:

- The 10 `shared-arch-i-*` and `shared-arch-i-midpath-dotdot*` fixture build
  scripts become compliant scripts (keep their `-I`/`/I` form and source so the
  arch-include purpose is preserved, add `-ffreestanding`, `-nostdlib`, the
  matching platform startup/env source, Windows console subsystem and
  `-lkernel32`; compliant fixture scripts need no `-o` target/file existence).
  Their expected exits/findings stay `0/-` or the one existing arch-header
  finding (the 0-expectation midpath cases stay 0 with no findings because
  `-I x/y/../../z` resolves to `z`, not `arch/`).
- `ignored-looking-file` (`tests/thread-pool/reproduce_race.c.fixture` with
  `int main(void) { return printf("x"); }`) expects
  `tests/thread-pool/reproduce_race.c:forbidden-call;tests/thread-pool/reproduce_race.c:hosted-main`.
- `empty-scan` no longer holds the formerly exempt math tools: replace its
  content with a no-op build-script fixture (for example
  `tests/empty/build-linux-amd64.sh.fixture` containing `echo noop`) so there
  are zero `.c`/`.h` under `tests/` and the empty-scan diagnostic remains.
- `pass-exempt-and-clean` is removed/replaced by non-exempt cleanup cases
  (valid `cli_main`/non-entry source; tools placed under
  `tests/math/tools/` are rejected with `banned-header`/`forbidden-call`/
  `hosted-main` in failing cases).
- Add failing/passing cases for grammar forms and every canonical build rule:
  arrays (`SOURCES=(...)` + `${SOURCES[@]}`), multi-line quoted scalar values,
  `${VAR}`, `$VAR`, `%VAR%`, `${CC}`/`$CC`/`%CC%`, quoted line continuations,
  canonical `SCRIPT_DIR`/`PROJECT_ROOT` and `%~dp0` (including trailing
  separator concatenations `%SCRIPT_DIR%test.exe`, `%SCRIPT_DIR%..\..\arch\...`,
  `%~dp0..\..\arch\...`, shell `$SCRIPT_DIR/../../arch`/`${SCRIPT_DIR}/...`),
  variable-expanded required sources/includes
  (`$PROJECT_ROOT/arch/config/linux-amd64/env.c`,
  `$ROOT/arch/startup/linux-amd64/linux.c`, `$SCRIPT_DIR/../../arch/...` as in
  config/freestanding/`shared-arch-i-scriptdir`) versus raw relative forms
  (`../../arch/...`), unknown command-substitution/undefined-variable construct
  (`build-unsupported-construct`), an unsupported-assignment-only script with
  zero compiler invocations (`build-unsupported-construct`, not a placeholder),
  missing `-ffreestanding`, missing `-nostdlib`, missing startup, missing env
  (assert distinct `build-missing-startup-source` vs
  `build-missing-env-source`), missing console subsystem, each forbidden flag
  (`-pthread`, `-static-libgcc`, `-shared-libgcc`, `-mwindows`,
  `-Wl,--subsystem,windows`), forbidden import libs (Linux `-lm`; Windows
  `-lmsvcrt`, `-luser32`), object-only `-c` missing `-ffreestanding`, compliant
  Windows/Linux scripts and no-op placeholders.
  List-key accumulation and duplicate single-valued key rejection are verified
  through alternate `--rules`/`-Rules` tables in both gates in addition to
  parity fixtures. Build-script violation fixtures include at least one valid
  `.c` source under `tests/` (so the source scan is non-empty) and expect only
  their intended findings. Both gates run the full retained manifest and agree
  on every row.

### Runner binary audit: PATH-only tools, per-tool partial absence, pre-build cleanup

Both runners audit binaries after the compile phase and before the run phase:

- **Pre-build cleanup and audit scope.** Only suites that have a platform
  build script for the current platform are built and audited; suites with no
  build script for the platform (for example `tests/archive`,
  `tests/compression` and `tests/fileAppendRing` on Linux) are skipped before
  build and are not predeleted, audited or executed. Before building each
  suite that has a platform build script (including no-op placeholder scripts,
  whose directory must not retain stale entry points), the runner deletes:
  (a) every existing candidate executable in that suite directory (Windows:
  regular file whose header begins `MZ` and name ends `.exe`; Linux: regular
  file whose header is ELF with `e_type` `ET_EXEC` or `ET_DYN`), and (b) the
  platform entry-point output file `test` on Linux / `test.exe` on Windows even
  when it is a non-ELF generated launcher (the `tests/path_type` Linux `test`
  shell wrapper is deleted and regenerated by its build script). It never
  deletes source files, build scripts, checked-in launchers (`test.bat`) or
  checked-in fixtures. This removes stale `test`/`test.exe`, stale generated
  launchers, helpers (`argv_child`, `argv_child.exe`, `startup_argv_child.exe`,
  `path_type` extra executables) and stale hosted artifacts. Relocatable `.o`
  (`ET_REL`) files are not candidates. After build, every remaining candidate
  in a built suite is fresh and is audited; no snapshot or mtime/hash
  heuristic. All fresh artifacts are audited, including helpers and
  multiple-binary outputs (`path_type` three executables, `process` helpers).
- **Tool resolution is PATH-only.** The runner resolves `objdump`/`nm`
  (Windows) and `readelf`/`nm` (Linux) only from `PATH`; it does not query
  `gcc -print-prog-name`. This makes absence controllable by a restricted
  `PATH`.
- **Per-tool partial absence.** Each tool's check is independent:
  - Windows: `objdump -p` inspects imported DLLs; `nm` inspects symbols.
    `objdump` absent → print
    `Binary audit skipped: objdump not available (import check)` and skip only
    imports; `nm` absent → print
    `Binary audit skipped: nm not available (symbol check)` and skip only
    symbols; if both absent both notices print. Available tool checks still
    run and can fail on violations.
  - Linux: `readelf` inspects program/dynamic headers (`PT_INTERP`, `DT_NEEDED`);
    `nm` inspects symbols. Missing `readelf` prints
    `Binary audit skipped: readelf not available (linkage check)`; missing `nm`
    prints `Binary audit skipped: nm not available (symbol check)`; available
    tool checks still run and can fail.
  - Tool absence never fails a run; suites still run using source/build-script
    gate verdicts. Notices name each absent tool.
- Windows with `objdump -p`: reject any import DLL not in the allowed OS import
  set (`kernel32.dll`, `advapi32.dll`, `ws2_32.dll`, `mswsock.dll`, case
  insensitive) — catches `api-ms-win-crt-*`, `ucrtbase`, `msvcrt`, `msvcr*`,
  `libgcc*`, `libstdc++*`. With `nm`: symbol-table presence means **defined
  code symbols** (GNU nm type letters `T`/`t`/`W`/`w`), not import `I` markers,
  which remain after `strip --strip-unneeded` on PE. When defined code symbols
  exist, require defined `cli_main` and `mainCRTStartup`, and reject defined
  exact `main`, `__tmainCRTStartup`, `__libc_start_main` and any defined
  `__mingw_*` symbol (never reject `mainCRTStartup`). When `nm` output has no
  defined code symbols (stripped PE with only `I`/`U`/section markers, or empty
  output), rely on the DLL import allowlist; do not require symbols. `nm`
  absent skips only the symbol check as specified above.
- Linux with `readelf`: reject any `PT_INTERP`, any `DT_NEEDED` entry
  (libc/libpthread/libgcc/libstdc++). With `nm`: if defined code symbols
  (`T`/`t`/`W`/`w`) exist, require `cli_main` and `_start`/`_start_c` and reject
  defined `main`, `__libc_start_main` and `__mingw_*`; stripped static ELF
  where `nm` reports `no symbols` or empty output is treated as "no symbols"
  (not an error) and passes on readelf's no-`PT_INTERP`/no-`DT_NEEDED` result.
- On any violation, report every offending artifact/reason, print a policy
  failure diagnostic, execute no test entry point, and exit non-zero (the
  compile phase already ran; this is a run-level policy failure, like a
  preflight gate failure, so no suite summary is required). Violations only
  occur from available tool checks; absence is never a violation.
- **Post-build audit failure test injection**: to verify audit failure while
  the preflight policy gate stays green, tasks 4.5/4.6 use a temporary suite
  with a valid `cli_main` source and a compliant-looking build script whose
  `gcc` invocation resolves to a PATH-injected wrapper (first in `PATH`) that
  ignores compiler args and copies a prebuilt hosted CRT/ELF fixture to the
  `-o` output path, exiting 0. The wrapper runs during the build after
  pre-build deletion, so the hosted artifact is fresh and the audit must report
  it, execute no suite and exit non-zero; temp suite/wrapper/fixture are
  removed afterwards.

### Documentation and QA guidance

`AGENTS.md`:

- Replace the hosted-test exemption sentence with the hard freestanding test
  policy: every suite/helper binary uses `-nostdlib -ffreestanding`, platform
  arch startup, `cli_main` (no hosted `main`), Windows only allowed OS import
  libs, Linux raw syscalls + startup `env.c`; no hosted pure-API exception.
- Document build-script rules and the bounded grammar, the Linux raw-syscall
  support unit and Windows Win32 seam replacement, host-only math tools at
  `tools/math/` with corrected relative paths/invocations, no exemptions, the
  canonical key names, gate extensions (`hosted-main`, build-script audit,
  `build-unsupported-construct`), PATH-only binary audit with per-tool skip
  notices, and that QA gate requires full matrix + gates + format/build-script
  checks + vendor smoke with freestanding entry-point binaries.
- Update Test Organization's completion line from `main()` to `cli_main(...)`.

QA gate expectations (in tasks.md, not implementation task verification):
run `./run-tests-linux-amd64.sh` and Windows runner on clean tree; run both
policy gates clean and in parity mode with identical verdicts; run
`check-format` and `check-build-scripts.sh`; verify binary audit reports no
hosted artifacts and no skipped-audit notice on the QA host; vendor into
`../fundamental-cli` and run Linux + Windows smoke tests, confirming the
vendored tree contains no test scaffolding including
`tests/test_sys_linux-amd64.c`; `openspec validate "freestanding-test-policy"
--strict`.

## Risks / Trade-offs

- **Startup intrinsic self-recursion** → implement with volatile/asm loops;
  inspect `objdump -dr`/`nm` at `-Os`/`-O0`; freestanding regression uses
  asm-label wrappers naming all four symbols and checks semantics.
- **Linux env link rule forgotten** → build-script gate requires distinct env
  key `build_link_required_env_source_linux`; missing it fails link with
  undefined `fun_arch_set_envp` and distinct `build-missing-env-source`.
- **Bounded grammar drift between awk and PowerShell** → exact grammar,
  normalization order, variable/array/quoting rules, unsupported-construct
  finding, textual path matching without existence check, and parity fixtures
  for every supported/unsupported form; migration task normalizes all scripts.
- **Raw-syscall shim policy boundaries** → unit is a `_linux` seam under
  `tests/`, avoids banned headers (`stdlib.h`, `time.h`, `string.h`), uses
  static storage instead of malloc; compiles under c17/gnu17/gnu11 and
  POSIX-feature define sets used by consumers; vendor scripts copy only
  `arch`/`src`/`include`/skills so it is never shipped.
- **Build-script text parsing vs multi-invocation scripts** → bounded grammar
  checks each expanded invocation; binary audit catches any actual hosted
  artifact, including helpers, after build.
- **Binary audit tool absence / stripped binaries** → PATH-only resolution,
  per-tool skip notices, absence never fails; stripped PE (`I`/`U` markers
  only) relies on DLL imports, stripped static ELF `no symbols` relies on
  readelf, unstripped defined code symbols (`T`/`t`/`W`/`w`) require
  `cli_main`/startup and reject hosted symbols; tasks verify stripped pass and
  unstripped hosted fail.
- **Stale helpers/artifacts** → pre-build deletion of every candidate
  executable (PE `.exe`/ELF ET_EXEC/ET_DYN, excluding launchers/`.o`) makes every
  post-build candidate fresh; tasks verify stale hosted artifact removal and
  fresh helper coverage.
- **Math variants missed** → include the 4 variant scripts in build-script
  tasks and gate sweep (`build-*-amd64*.sh/.bat` glob), plus `-c` object
  `-ffreestanding` rule.
- **Math tool path breakage** → explicit `OUTPUT_DIR "../../tests/math/test_data"`
  (run from `tools/math`) and `"../../tests/math/test_harness.h"` /
  `"../../tests/math/test_data/q8_dequant_f32_golden.h"` includes, with host
  compile/run target checks in temp layout.
- **Config sanitizer hook incompatibility** → remove the ASan extra-flag hook
  rather than allow a hosted sanitizer runtime under `-nostdlib`.
- **Existing parity fixtures invalidated** → update all 10 arch-i fixture
  build scripts, `ignored-looking-file` hosted-main expectation, `empty-scan`
  content, remove exempt fixture; task 4.4 proves full retained corpus pass on
  both gates.
- **Host tools path** → `tools/math/` is outside `tests/` and outside vendored
  `arch/`/`src/`/`include/`; code-format still tracks `.c`/`.h` there, but the
  policy gate and suite builds do not scan or build them.

## Migration Plan

Commit/step order follows the four phases above (Foundation → Entry points →
Build scripts → Gates/docs). Rollback is a normal revert of the phase commits;
because the hard gate turns on in phase 4, phases 1-3 can be developed and
verified independently against individual suites. After QA and security gates,
archive with `openspec archive freestanding-test-policy`.

## Open Questions

None; all decisions are settled in the sections above.
