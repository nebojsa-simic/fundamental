# AGENTS.md - Fundamental Library Development Guide

## 🤖 AI Agents: Use the fundamental-expert Skill

**Before writing ANY demo or test code:**

```
/fundamental-expert
```

This skill provides:

- ✅ **Correct API patterns** - Knows exact function names and signatures
- ✅ **Build script templates** - Has all source file locations
- ✅ **Common pitfalls** - Warns about mistakes before you make them
- ✅ **Working examples** - Copy-paste patterns for every module

**The skill was created from the codebase and knows:**

- All module interfaces and implementations
- Platform-specific source locations (`arch/*/`)
- Correct async/streaming patterns
- Memory management requirements

**Using the skill prevents:**

- ❌ Wrong function names (e.g., `fun_file_read()` vs `fun_read_file_in_memory()`)
- ❌ Missing source files in build scripts
- ❌ Stdlib dependencies in library code
- ❌ Memory leaks from un-freed allocations

---

## ⚠️ CRITICAL: Before Writing Demo/Test Code

**MUST complete ALL steps before writing code:**

1. **Load the skill** - `/fundamental-expert` and ask for patterns
2. **Read the header** - `cat include/fundamental/<module>/<module>.h` - find exact function names
3. **Copy test build patterns** - `cat tests/<module>/build-windows-amd64.bat` - exact source files
4. **Verify source locations** - `ls src/<module>/` AND `ls arch/<module>/<platform>/`
5. **String is typedef** - `typedef const char *String` - just pass `"text"` directly
6. **File I/O is async** - `fun_read_file_in_memory(Read)` NOT `fun_file_read()`
7. **File sources in arch/** - `arch/file/<platform>/fileRead*.c` NOT `src/file/`
8. **Write minimal first** - Compile before adding features
9. **Build immediately** - No features until clean compile
10. **Test both platforms** - Windows AND Linux
11. **Run validator** - `../../demos/validate-demo.bat` before committing

**Skipping these steps guarantees wasted time.**

## 🚨 Pre-Push Checklist (Vendor + Smoke Test)

**Before `git push` for ANY change**, vendor the library into
`../fundamental-cli` and run its smoke tests there to verify the vendored
library doesn't break `fundamental-cli`:

1. **Vendor** the latest sources into `fundamental-cli/vendor/fundamental/`:
   - Windows: `cd ..\fundamental-cli && vendor-fundamental.bat`
   - Linux:   `cd ../fundamental-cli && ./vendor-fundamental.sh`

   ⚠️ `xcopy`/`cp` do NOT delete removed files — manually remove any stale
   files from `fundamental-cli/vendor/fundamental/` after vendoring.

2. **Run smoke tests** (full `fun init` → vendor → `fun build` → run cycle):
   - Windows: `smoke-test-windows-amd64.bat`
   - Linux:   `./smoke-test-linux-amd64.sh`

Both must pass before pushing. This catches library changes that break the
vendored build — new/removed source files, symbol changes, or freestanding
/stdlib regressions.

## Build Commands

### Full Test Suite

- **Windows**: `run-tests-windows-amd64.bat` - Run all tests by iterating through `tests\*` directories
- **Linux**: `./run-tests-linux-amd64.sh` - Run all tests by iterating through `tests/*/` directories
- Both runners execute **every** suite, even after one fails, then print a
  summary: `passed=<n> failed=<n> skipped=<n>`, preceded by the list of failed
  suites when there are any. They exit non-zero if any suite failed, and end on
  `All tests completed successfully` on a clean run.
- A suite is reported as **skipped**, never as passing and never as a failure,
  when it has no build script for the platform or when its build script
  succeeds without producing a test entry point (`test`, `test.exe`, or
  `test.bat`).
- Linux takes about 80 seconds for the full suite; a red run costs up to that
  full time instead of stopping early.

### Individual Component Builds

- **Windows**: Navigate to specific test directory and run: `.\build-windows-amd64.bat`
- **Linux**: Navigate to specific test directory and run: `./build-linux-amd64.sh`
- Individual test executables are named `test.exe` (Windows) or `test` (Linux)
- **Compiler**: All build scripts use `gcc` (MinGW on Windows, native on Linux). Never use `cl.exe`, `ccl.exe`, or any MSVC compiler. Use `set CC=gcc` in batch files, `CC=gcc` in shell scripts.

### Running Individual Tests

- Each test directory contains its own build script
- Execute test after successful build: `.\test.exe` (Windows) or `./test` (Linux)

## Lint Commands

- **Windows**: `code-format.bat` - runs `clang-format -i -style=file` over every
  tracked `.c`/`.h` file. The list comes from `git ls-files`, so untracked,
  ignored and vendored trees are never rewritten and the script is safe to run
  at any time
- **Linux**: `./code-format.sh` - Unix equivalent using bash script
- **Format check**: `check-format.bat` / `./check-format.sh` (WSL or Git Bash) -
  non-destructive equivalent: runs `clang-format --dry-run --Werror
  -style=file` over the same tracked list, prints
  `Not clang-format clean: <path>` for every file that would change, and exits
  non-zero. A clean run prints `Format check passed (<n> files)` and exits 0;
  a missing `clang-format` or a checkout with no tracked C sources also fails.
  The tree is clean with `clang-format 22.1.8`; another major version may
  report different files, so upgrading the formatter is a deliberate reformat
  commit. See `openspec/specs/format-gate/spec.md`.
- Code formatter uses `.clang-format` configuration (based on Linux kernel style)
- `src/crypto/tls_root_certs.c` is generated by
  `scripts/generate-root-certs.c`; run `clang-format -i -style=file` on the
  regenerated file before committing it, or the format check fails
- **Build-script check**: `./check-build-scripts.sh` (WSL or Git Bash) - fails
  when a test build script ends on a command that can mask a failed compile: a
  trailing `echo`/`printf`/`true`/`rm`-style command, or a `sh`/`bash`
  `if ... fi`. It also fails on a bare `exit` in a Windows build script. A
  success message is allowed only before an explicit `exit 0` / `exit /b 0`
  tail; see `openspec/specs/build-script-hygiene/spec.md`.

## Test Commands

- Individual tests: Run specific `test.exe` (Windows) or `test` (Linux) in each component's test directory
- Batch testing (Windows): Execute `run-tests-windows-amd64.bat` to run every test suite and print a passed/failed/skipped summary; exits non-zero if any suite failed
- Batch testing (Linux): Execute `./run-tests-linux-amd64.sh` to run every test suite and print a passed/failed/skipped summary; exits non-zero if any suite failed
- Each test follows the same pattern:
  - Compile with build script  
  - Execute if compilation succeeds
  - Return exit code for failure

### Test Modules

Current test directories:

- `async/` - Async operations and process spawn
- `collections/` - Dynamic arrays
- `config/` - Configuration cascade, INI parsing, INI key enumeration
- `console/` - Console I/O
- `error/` - File/stream error taxonomy: missing file, non-regular target, EOF,
  permission, lock timeout, platform mapping tables
- `filesystem/` - Directory and path operations
- `hashmap/` - Hash map operations
- `memory/` - Memory allocation
- `process_spawn/` - Process execution
- `rbtree/` - Red-black trees
- `set/` - Set operations
- `shutdown/` - Shutdown framework and signal handling
- `stream/` - Stream I/O
- `string*/` - String operations (conversion, operations, template)
- `file*/` - File I/O (read, write, append, lock)
- `bignumber/` - Variable-width big-number arithmetic
- `crypto/` - SHA-256/384, HMAC, AES-GCM, ECDH/ECDSA, RSA, X.509, PEM
- `network/` - TCP/UDP client
- `network-server/` - TCP/UDP server
- `dns/` - DNS A-record resolution
- `tls/` - TLS 1.2 handshake, record layer, PRF, ClientHello
- `http/` - HTTP/1.1 GET client (content-length, chunked, redirects, truncation)
- `stackprobe/` - Freestanding Windows stack-probe helper and freestanding startup

## Test Source Policy

Every suite-built `.c`/`.h` file under `tests/` follows the source policy
(see `openspec/specs/test-stdlib-cleanup/spec.md`):

- **Banned C stdlib**: `<assert.h>`, `<ctype.h>`, `<math.h>`, `<stdio.h>`,
  `<stdlib.h>`, `<string.h>` and `<time.h>` headers, plus their forbidden
  function/macro calls and object tokens (full closed lists in the rule table)
  are rejected unconditionally in both shared sources and platform seams.
  Use the library instead: `fun_console_*` for output, `fun_memory_*` for
  memory, `fun_string_*` (including `fun_string_from_hex`) for strings,
  `fun_math_*` for math, `fun_timing_*`/`fun_async_await*` for time and waits,
  and the file/filesystem walk primitives for file and tree I/O.
- **Shared sources** (any scanned file whose basename does not contain
  `_linux` or `_windows`) stay platform-neutral. They may include only
  `"fundamental/..."` headers, repository-local test helper headers,
  library-internal project headers under `src/`, and `<stdint.h>`,
  `<stddef.h>`, `<stdbool.h>`. OS/arch headers, platform `#if`/`#ifdef`/
  `#ifndef`/`#elif` conditionals and shared arch-layer symbols (see the rule
  table; e.g. `fun_platform_get_executable_dir`) are rejected. Project headers
  must use quoted `"..."` form; angle `<>` form is accepted only for the three
  allowed standard headers. Quoted includes resolve against the including
  file's directory, the suite's `build-*-amd64*` `-I`/`/I` directories, then
  `include/`, and must resolve to a file under `include/fundamental/`, `src/`
  or `tests/`.
- **Platform seams** (`*_linux*`/`*_windows*` basenames, including `.h` units)
  use native OS headers/APIs only for inherently OS-specific test scaffolding
  and operations with no library primitive: env/process/cwd/temp, rename/move
  (seam-only POSIX `rename`/`renameat`, Windows `MoveFile*`), named
  pipes/FIFOs/symlinks, ACL/ownership/permissions, error mapping, page size,
  raw socket/thread test peers, OS thread/sleep helpers, native non-truncating
  fixture create/stat/listing and file deletion (`unlink`/`DeleteFileA`), and
  unexposed metadata. Use implemented semantically matching library primitives
  (`fun_filesystem_create_directory`/`remove_directory`/`list_directory`,
  `fun_file_size`, `fun_file_exists`, `fun_filesystem_create_file`,
  `fun_file_open`/`fun_write_memory_to_file`/
  `fun_read_file_in_memory`, `fun_filesystem_walk_*`) where they exist;
  `fun_filesystem_create_file` creates or truncates a zero-length file on both
  Linux and Windows. The banned C stdlib set still applies in seams.
- **No test-source exemptions**: every `.c`/`.h` under `tests/` is audited,
  including anything placed under `tests/math/tools/`. There is no
  `exempt_file` rule table category or exempt path.
- **Host-only math tools**: `tools/math/generate_golden.c` and
  `tools/math/debug_q8.c` are host-only development tools outside `tests/`
  and are neither built by suites nor scanned by the gate. They keep host C
  stdlib usage. `generate_golden.c` has `OUTPUT_DIR` `"../../tests/math/test_data"`
  and is run from `tools/math/` (so output targets `<repo>/tests/math/test_data`):
  compile with `gcc -std=gnu17 -O2 tools/math/generate_golden.c -lm -o <temp>/generate_golden`
  (gnu17/default host headers expose `M_PI` on glibc; `_USE_MATH_DEFINES` is
  MSVC-only). `debug_q8.c` includes `"../../tests/math/test_harness.h"` and
  `"../../tests/math/test_data/q8_dequant_f32_golden.h"`; compile from the
  repo root with `gcc --std=c17 -I include tools/math/debug_q8.c src/math/math_scalar.c src/math/math_kernels.c src/math/math_init.c arch/math/linux-amd64/cpu_features.c arch/math/scalar/vector.c arch/math/scalar/vector_mxfp4.c -lm -o <temp>/debug_q8`.
- **Freestanding test binaries**: every suite executable and helper built
  from `tests/` is a freestanding binary: compiled with `-ffreestanding`,
  `-Os`, `-fno-builtin` and `-fno-tree-loop-distribute-patterns`, linked with
  `-nostdlib` and the platform arch startup unit
  (`arch/startup/windows-amd64/windows.c` or
  `arch/startup/linux-amd64/linux.c`), and entered through
  `int cli_main(int argc, const char **argv)` (never a hosted `main`). On
  Windows each link also uses `-Wl,--subsystem,console` and only allowed OS
  import libraries `-lkernel32`, `-ladvapi32`, `-lws2_32`, `-lmswsock`. On
  Linux each link also includes `arch/config/linux-amd64/env.c` (startup
  environment capture) and uses no `-l*` or `-pthread` flags (raw syscalls
  only). Helpers (`argv_child`, `startup_argv_child`, the three `path_type`
  binaries) follow the same rules. No hosted test binary and no hosted "pure
  API suite" exception exists.
- **Startup memory intrinsics**: neither arch startup unit defines `memcpy`,
  `memset`, `memmove` or `memcmp`; a `-nostdlib -ffreestanding` link that needs
  one of those symbols fails rather than resolving it from the startup object.
  Every real test build script compiles with all three canonical flags `-Os`,
  `-fno-builtin` and `-fno-tree-loop-distribute-patterns` so GCC cannot
  synthesize byte loops in tests or `fun_memory_*` implementations into
  unresolved `mem*` calls. The positive synthesis-enabling flags `-fbuiltin`
  and `-ftree-loop-distribute-patterns` are forbidden (`build-forbidden-flag`)
  even alongside the required negative flags, because GCC applies the last
  option and they would re-enable the synthesis. If a test still fails to link
  with an undefined `mem*` reference at `-Os`, rewrite the test source to use
  the matching `fun_memory_*` primitive (`fun_memory_copy`, `fun_memory_fill`
  or `fun_memory_compare`), never reintroduce startup memory intrinsics.
  `tests/freestanding` covers only the clock, TLS isolation and thread pool.
- **Linux raw-syscall support unit**: `tests/test_sys_linux-amd64.c` is a
  test-only seam unit supplying the closed POSIX symbol surface used by Linux
  test seams (files, `umask`, process, clone/futex/TLS threads, `getdents64`
  directories, raw sockets/select/byte order, errno, `usleep`, `mkdtemp`) with
  raw x86-64 syscalls and no banned C stdlib headers/calls. It lives under
  `tests/` and is never vendored. The 18 seam suites link it; the
  `tests/file_page_size` seam reads `AT_PAGESZ` from `/proc/self/auxv`
  (no `sysconf`), and the `tests/filesystem` seam uses
  `fun_arch_get_envp()` instead of `environ`.
- **Windows file seams**: `tests/fileRead`, `tests/fileWrite` and
  `tests/fileAppendRing` Windows seams use `CreateFileA`, `WriteFile`,
  `CloseHandle`, `DeleteFileA` and `SetFileAttributesA` for fixture
  create/write/delete/read-only handling instead of POSIX `open`/`write`/
  `close`/`unlink`/`chmod`.
- **Bounded build-script grammar**: every `tests/*/build-*-amd64*.sh`/`.bat`
  line (including inert commands, assignments and non-compiler commands) must
  stay within the policy gate's strict script-wide grammar. Shell normalization
  strips `#` comments, removes backslash-newline continuations outside single
  quotes, joins quoted strings across lines, and skips only the confined
  `cat > <target> << 'DELIM'` / `<< DELIM` heredoc form; batch normalization
  strips one leading `@`, drops `REM`/`::` lines, joins only an unquoted final
  `^` line-continuation character (no trailing spaces/tabs), and tokenizes in
  order. Any other unquoted inline `^` on any batch line (including `REM`/`::`
  comment lines, inert lines, or `^` followed by trailing whitespace) is
  rejected as `build-unsupported-construct`; a trailing caret inside an open
  double quote is literal, not a continuation, and quoted `^` stays literal.
  A `REM` line is a complete physical line (never joined to the next line);
  its trailing unquoted `^` is rejected while the next line is audited
  separately. Top-level shell commands split on `;`, `&&`, `||` and logical
  newlines; unquoted single `&` or `|` is rejected. Unquoted `>`/`<` are
  accepted only in the confined heredoc form; unquoted `(`/`)` only in
  supported shell arrays (`NAME=(...)`/`[@]`) and canonical
  `SCRIPT_DIR`/`PROJECT_ROOT` `"$(cd ... && pwd)"` assignments, or supported
  batch inert `if ... (` block opener/standalone `)` closer lines. Shell
  unquoted `{`/`}` outside `${...}` is rejected (quoted braces are literal).
  Shell assignment-prefixed commands (any unquoted whitespace followed by a
  command tail after an assignment RHS, e.g. `A=1 $C ...` or
  `CFLAGS=-O2 cc ...`) and assignments to `IFS` are rejected; pure scalar
  assignments require no unquoted whitespace after the RHS. Unquoted shell
  array expansion (`${ARR[@]}`/`${ARR[*]}`) is rejected—only quoted
  `"${ARR[@]}"`/`"${ARR[*]}"` is allowed—and reassigning a name previously
  assigned as an array to a scalar is rejected. Batch scalar `set` values
  containing `^` or `"` and expansions leaving unbalanced quote state are
  rejected, and a variable-expanded command word must be exactly one token
  (multi-token `%CC%`/`$CC` forms are rejected). Batch single-line `if` command
  tails are accepted only for literal safe `echo ...` or `exit /b <N>` forms
  (block opener `if ... (` remains allowed and its body lines are audited
  normally); variable-expanded or compiler tails are rejected. Assignments
  evaluated in
  script order support shell scalars and arrays (`NAME=(...)`, expanded only as
  quoted `"${NAME[@]}"`/`"${NAME[*]}"`) and batch `set NAME=value` with
  recursive `%NAME%` substitution. Supported expansions are `$NAME`/`${NAME}`, `%NAME%`,
  `%~dp0`, canonical `SCRIPT_DIR`/`PROJECT_ROOT` forms and script variables
  derived from them; shell `SCRIPT_DIR`/`%SCRIPT_DIR%` separator conventions
  are deterministic (shell `$SCRIPT_DIR` has no trailing slash; batch
  `%~dp0`/`%SCRIPT_DIR%` include the trailing separator so
  `%SCRIPT_DIR%test.exe` and `%SCRIPT_DIR%..\..\arch\...` concatenate
  correctly). Required source/include paths normalize textually without
  filesystem existence checks; variable-expanded tokens are scan-root-anchored
  and never double-prefixed with `tests/<suite>`, raw relative tokens resolve
  against `tests/<suite>`. Compiler invocations are top-level `gcc` / `$CC` /
  `%CC%` commands with `-c` detected as object-only; globs, command
  substitutions/backticks, extra leading `@`, and command-executing wrappers
  (`call`, `eval`, `source`, `.`, `exec`, nested `cmd`/shells) are reported as
  `build-unsupported-construct` even when no compiler invocation follows. A
  shell or batch compiler invocation token starting with `@` (a GCC response
  file such as `@flags.rsp`) is also reported as `build-unsupported-construct`;
  response files cannot be audited without expansion. Inert commands (`echo`,
  `strip`, `cd`, `chmod`, `setlocal`, `if`, `exit`, `nm`, etc.) are ignored
  only after their line syntax is validated. A script with zero compiler
  invocations and no unsupported assignment/construct is a no-op placeholder
  (the five Linux-only Windows placeholders stay unchanged).
- **Canonical rule table**: `scripts/test-stdlib-policy.txt` is LF-pinned and
  read by both gates. Single-valued keys (`hosted_entry_point`,
  `build_compile_required_flag`,
  `build_compile_required_optimization_flag`,
  `build_compile_required_no_builtin_flag`,
  `build_compile_required_no_tree_loop_distribute_patterns_flag`,
  `build_link_required_flag`,
  `build_link_required_flag_windows`,
  `build_link_required_startup_source_windows`,
  `build_link_required_startup_source_linux`,
  `build_link_required_env_source_linux`) appear at most once; a repeated
  single-valued key is a rules-table error with identical non-zero exit on
  both gates. List-valued keys may repeat and accumulate: existing source
  lists plus `build_allowed_import_lib` (`kernel32`, `advapi32`, `ws2_32`,
  `mswsock`) and `build_forbidden_flag` (`-pthread`, `-static-libgcc`,
  `-shared-libgcc`, `-mwindows`, `-Wl,--subsystem,windows`, `-fbuiltin`,
  `-ftree-loop-distribute-patterns`). `exempt_file` is
  removed. Alternate tables use `--rules <file>` / `-Rules <file>` (including
  CRLF copies) without modifying the canonical file.
- **Policy gate**: `./check-test-stdlib.sh` (Linux/WSL/Git Bash) and
  `check-test-stdlib.ps1` (PowerShell 7) walk `.c`/`.h` files under `tests/`
  without consulting ignore files and audit every `tests/*/build-*-amd64*.sh`/
  `.bat` script with the bounded grammar. Source rules add `hosted-main` for
  whole-word `main` followed by `(` in code (comments/strings ignored, no
  exemption). Build-script findings use the canonical names
  `build-unsupported-construct`, `build-missing-ffreestanding`,
  `build-missing-os`, `build-missing-no-builtin`,
  `build-missing-no-tree-loop-distribute-patterns`, `build-missing-nostdlib`,
  `build-missing-startup-source`, `build-missing-env-source`,
  `build-missing-console-subsystem`, `build-forbidden-flag` and
  `build-forbidden-import-lib`. Options
  `--root <dir>` / `-Root <dir>` and optional `--parity [<cases-dir>]` /
  `-Parity [<cases-dir>]` support alternate scan roots and the checked-in
  parity fixture corpus (default `scripts/test-stdlib-policy-cases/`);
  every payload file (including build-script payloads) uses the `.fixture`
  suffix, contains literal script syntax, and is outside the format gate with
  bytes pinned by `scripts/test-stdlib-policy-cases/** -text` in
  `.gitattributes`.
- **Output**: findings are deduplicated per `(path, rule)` and sorted
  byte-wise/ordinal as `<path>:<rule>` lines; a clean scan prints
  `Test source policy check passed (<n> files audited, <m> build scripts audited)`,
  an empty source scan prints `No suite-built test source found to audit` and
  exits non-zero. The token check matches direct `identifier(` calls; calls
  hidden behind function pointers, parenthesized call casts or macro aliases
  are a documented limitation.
- **Runner preflight and binary audit**: both `run-tests-linux-amd64.sh` and
  `run-tests-windows-amd64.ps1` run the policy gate before compiling or
  executing any suite; a gate failure prints the diagnostic and exits
  non-zero without launching any suite build or test. Suites with a platform
  build script first have existing candidate executables (Windows regular
  `MZ` `.exe`; Linux ELF `ET_EXEC`/`ET_DYN`; `.o` excluded) and generated
  `test`/`test.exe` deleted before build, never deleting sources, build
  scripts, checked-in launchers (`test.bat`) or fixtures; suites without a
  platform build script are skipped before build and never predeleted,
  audited or executed. After compile, every fresh candidate executable
  (including helpers and multi-binary suites) is audited using only tools
  found on `PATH`: Windows `objdump -p` rejects imported DLLs outside the
  allowed OS set (`kernel32.dll`, `advapi32.dll`, `ws2_32.dll`,
  `mswsock.dll`, case-insensitive); Windows `nm` treats only defined code
  symbols (`T`/`t`/`W`/`w`) as a symbol table, requiring defined `cli_main`
  and `mainCRTStartup` and rejecting defined exact `main`,
  `__tmainCRTStartup`, `__libc_start_main` and `__mingw_*` (never rejecting
  `mainCRTStartup`); stripped PE with only `I`/`U` markers or empty `nm`
  output relies on the DLL import allowlist. Linux `readelf` rejects any
  `PT_INTERP` or `DT_NEEDED`; Linux `nm` with defined code symbols requires
  `cli_main` and `_start`/`_start_c` and rejects `main`, `__libc_start_main`
  and `__mingw_*`; stripped static ELF `no symbols`/empty output relies on
  `readelf` only. Missing tools print independent notices
  `Binary audit skipped: objdump not available (import check)` /
  `Binary audit skipped: nm not available (symbol check)` (Linux:
  `readelf ... (linkage check)` / `nm ... (symbol check)`); tool absence never
  fails a run, and an available sibling still audits and can fail. Binary
  violations report every offending artifact/reason, execute no test entry
  point, and exit non-zero as a run-level policy failure.
- **QA gate guidance**: before archive or merge, run the full matrix on both
  platforms (`./run-tests-linux-amd64.sh` and the Windows runner), both policy
  gates clean and in parity mode with identical verdicts and all 111 scripts
  accepted, confirm runner binary audit reports no hosted artifacts and no
  skipped-tool notices on the QA host (stripped freestanding binaries pass on
  imports/no-symbols), run `check-format` and `check-build-scripts.sh`, vendor
  into `../fundamental-cli` and run its Linux + Windows smoke tests (confirm
  the vendored tree has no `tests/` scaffolding or `tests/test_sys_linux-amd64.c`),
  and run `openspec validate "freestanding-test-policy" --strict`.

## OpenSpec Workflow

This project uses OpenSpec for specifications and change management:

- Specifications stored as Markdown in `openspec/specs/`
- Changes managed in `openspec/changes/` with corresponding artifacts:
  - `proposal.md` - Change proposals and justification
  - `design.md` - Technical design and architecture decisions  
  - `spec.md` - Detailed functional specifications in Gherkin format
  - `tasks.md` - Engineering tasks and implementation breakdown
- Validate changes with: `openspec validate <change-name>`
- Run validation across all specs: `openspec validate --specs`
- Run validation across all changes: `openspec validate --changes`

### OpenSpec Skill-Based Commands

AI agents can use specialized OpenSpec skills for guided workflow assistance:

- `openspec-propose` - Propose a new change with all artifacts generated in one step. Use when describing what to build and get a complete proposal with design, specs, and implementation tasks.
- `openspec-explore` - Enter exploration mode - a thinking partner for investigating problems, clarifying requirements, and exploring solutions before implementation.
- `openspec-apply-change` - Implement tasks from an OpenSpec change. Use when implementing, continuing, or working through implementation tasks.
- `openspec-archive-change` - Archive a completed change in the experimental workflow. Use when finalizing and archiving changes after implementation completion.

### OpenSpec Command Examples

- List all available changes: `openspec list`
- Validate specific module: `openspec validate memory` or `openspec validate async`
- Validate entire architecture: `openspec validate --all`
- Check change status: `openspec validate <change-id>`

### OpenSpec CLI Priority Rule

**CRITICAL**: Before manually implementing any OpenSpec workflow steps:

1. **Check for built-in CLI commands first**:

   ```bash
   openspec --help                    # Discover all available commands
   openspec <command> --help          # Get command-specific options
   ```

2. **Prefer CLI commands over manual implementation**:
   - `openspec archive <change>` - Archives changes and syncs specs automatically (DO NOT implement manually)
   - `openspec status --change <name>` - Check artifact completion status
   - `openspec instructions apply --change <name>` - Get implementation guidance
   - `openspec validate <change>` - Validate changes and specs

3. **Manual implementation is ONLY needed when**:
   - No CLI command exists for the operation
   - The CLI explicitly delegates to manual steps

**Why this matters**: Skills describe the *workflow*, but the CLI may automate it. Always discover commands before implementing manually.

### OpenSpec CLI Error Handling

**When the CLI reports warnings or errors:**

1. **DO NOT bypass the CLI** - Never manually move directories, edit OpenSpec files, or run git commands to "fix" what the CLI is handling
2. **Read the error carefully** - The CLI will tell you exactly what needs fixing (e.g., missing sections, incomplete tasks)
3. **Fix the underlying issue** - Update the spec/tasks/proposal as the error indicates
4. **Re-run the CLI command** - Let the CLI complete the operation after fixes are applied

**Explicitly Forbidden:**

- ❌ `mv openspec/changes/<name> openspec/changes/archive/` - Use `openspec archive <name>` instead
- ❌ `git add openspec/...` for OpenSpec changes - The CLI handles commits
- ❌ `git commit -m "Archive..."` for OpenSpec archives - The CLI handles commits
- ❌ Manually editing tasks.md to mark tasks complete just to satisfy archive - Fix actual implementation

**If the CLI fails repeatedly:**

1. Document the exact error message
2. Ask the user for guidance before attempting workarounds
3. The CLI is the source of truth - if it says something is wrong, it is wrong

### OpenSpec Archive Checklist

Before archiving a change, verify:

- [ ] All tasks in `tasks.md` are marked complete (`- [x]`)
- [ ] All artifacts show status `done` in `openspec status --change <name>`
- [ ] Delta specs are synced (run sync if prompted)
- [ ] **Run `openspec archive <name>` and let it handle everything**

**After running `openspec archive`:**

- The CLI will move the directory to `openspec/changes/archive/`
- The CLI will sync specs to `openspec/specs/`
- Some CLI versions also create the git commit; **verify with `git status`**
  (observed: `openspec` 2.1.1 archives and syncs but does not commit)
- **DO NOT** run `git add` or `git commit` for OpenSpec archive operations
  unless the CLI did not commit and the user explicitly asked you to

### OpenSpec Archive: Never Do This

**The following actions are explicitly forbidden when archiving OpenSpec changes:**

| ❌ Forbidden | ✅ Correct Approach |
|-------------|-------------------|
| `mv openspec/changes/<name> openspec/changes/archive/` | `openspec archive <name>` |
| `git add openspec/changes/archive/` | CLI handles this automatically |
| `git commit -m "Archive..."` | CLI handles this automatically |
| Manually editing tasks.md checkboxes | Fix actual implementation, then run CLI |
| Bypassing CLI validation errors | Fix the reported issues, then retry CLI |
| Running archive twice to "force" it | Ask user for guidance if CLI fails |

**If `openspec archive` reports errors:**

1. Read the error message - it tells you exactly what's wrong
2. Fix the underlying issue (incomplete tasks, missing spec sections, etc.)
3. Re-run `openspec archive <name>`
4. If it still fails, ask the user - do NOT attempt manual workarounds

**Remember:** The CLI is the source of truth. If validation fails, something is genuinely incomplete.

---

## AI Agent Skills

This project includes specialized skills for AI coding agents (Opencode, Claude Code) that provide copy-paste examples for common Fundamental Library operations.

### Available Skills

Skills are located in `.opencode/skills/` and cover these domains:

| Skill | File | Description |
|-------|------|-------------|
| **File I/O** | `fundamental-file-io.md` | Read, write, append files, stream-based I/O |
| **Memory** | `fundamental-memory.md` | Allocate, free, copy, fill, compare memory |
| **Console** | `fundamental-console.md` | Output text, progress bars, error messages |
| **Directory** | `fundamental-directory.md` | Create, list, remove directories, iterate files |
| **String** | `fundamental-string.md` | Copy, join, template, convert, compare strings |
| **Collections** | `fundamental-collections.md` | Arrays, hashmaps (including `fun_hashmap_for_each`), sets, red-black trees |
| **Async** | `fundamental-async.md` | Await results, poll status, spawn processes |
| **Config** | `fundamental-config.md` | Load configuration, cascade sources, get values, enumerate INI keys |
| **Shutdown** | `fundamental-shutdown.md` | Graceful shutdown, cleanup handlers, Ctrl+C handling |
| **Network** | `fundamental-network.md` | Async TCP/UDP client, address parse, TLS connect/upgrade |
| **HTTP** | `fundamental-http.md` | Async HTTP/1.1 GET over HTTP/HTTPS, redirects, chunked, truncation |
| **DNS** | `fundamental-dns.md` | Resolve hostnames to IPv4 (A-record) over UDP |
| **TLS** | `fundamental-tls.md` | TLS 1.2 client, root CA bundle, `tls.ca_bundle` override |
| **Crypto** | `fundamental-crypto.md` | SHA-256/384, HMAC, AES-GCM, ECDH/ECDSA P-256/P-384, RSA verify, X.509 |
| **Index** | `fundamental-skills-index.md` | Central index with cross-references |

### Using Skills

**For AI Agents:** When implementing Fundamental Library code:

1. **Identify the task**: "I need to read a file"
2. **Find the skill**: See table above or check `fundamental-skills-index.md`
3. **Copy the pattern**: Use the example as a template
4. **Adapt to context**: Modify paths, sizes, error handling as needed

**Example Workflow:**

```
User: "Read a config file and parse it"

Agent workflow:
1. Load fundamental-file-io.md for file reading pattern
2. Load fundamental-memory.md for buffer allocation
3. Load fundamental-string.md for string parsing or templating
4. Combine patterns into working code
```

**Shutdown Workflow:**

```
User: "Handle Ctrl+C gracefully and save state"

Agent workflow:
1. Load fundamental-shutdown.md for cleanup handler pattern
2. Load fundamental-file-io.md for state file writing
3. Register cleanup in cli_main(): startup runs implicitly before it (arch
   entry point calls fun_startup_run(argc, argv); hosted __main() calls
   fun_startup_run(0, NULL)), so registration is after signal-handler install
   but before the real work (safe for interactive programs); Ctrl+C does not
   invoke handlers registered after startup
4. Use FILE_DURABILITY_SYNC in cleanup for data safety
```

### Skill Format

All skills follow this structure:

- **Quick Reference** - Table of common tasks and functions
- **Task Examples** - Copy-paste code with full error handling
- **Key Points** - Important notes and gotchas
- **See Also** - Links to related skills and headers

### Design Principles

Skills reinforce Fundamental Library patterns:

- **Allocate → Operate → Check Error → Use → Cleanup** - Consistent flow in all examples
- **Error handling mandatory** - Every example shows error checking
- **Memory safety** - Every allocation has corresponding free
- **Cross-references** - Skills link to related skills for discovery

### For Users

Skills can serve as:

- **Usage examples** - See how to use library functions correctly
- **Learning resource** - Understand library patterns and conventions
- **Quick reference** - Look up common operations without reading headers

## Module Notes

### Config Key Enumeration

To list the keys that exist in an INI source (not CLI or environment), use
`fun_config_for_each_ini()` from `fundamental/config/config.h`:

```c
static bool visit_ini_pair(String key, String value, void *context)
{
    (void)context;
    // key/value point into the Config; valid until fun_config_destroy()
    fun_console_write_line(key);
    return true; /* false stops early; that is still a successful walk */
}

size_tResult walk = fun_config_for_each_ini(config, visit_ini_pair, NULL);
// walk.value == number of pairs visited (includes the pair that stopped it)
```

- Only INI pairs are visited; `--config:` and `APPNAME_` values are excluded.
- Order is unspecified. Lines the parser ignores (comments, blank lines,
  section headers, malformed lines) are absent.
- NULL `Config` or NULL visitor returns `ERROR_CODE_NULL_POINTER`; a missing INI
  file succeeds and visits zero pairs.
- For generic map traversal, use `fun_hashmap_for_each()` (same callback shape;
  return `false` to stop). Do not mutate or destroy a map during the walk.
- INI keys/values are untrusted text: the parser preserves control bytes.
  Escape or validate them before printing to a terminal or log.

See `.opencode/skills/fundamental-config.md`,
`.opencode/skills/fundamental-collections.md`, and `demos/ini-config/`.

### HashMap First-Wins Insert

`fun_hashmap_put()` replaces the stored value (last-wins). When the first value
must win — duplicate INI keys, layered configuration — use
`fun_hashmap_put_if_absent()` from `fundamental/hashmap/hashmap.h`:

```c
boolResult inserted = fun_hashmap_put_if_absent(&map.map, &key, &value);
if (inserted.value) {
    /* the key was absent and the pair was copied in */
}
```

- Present key: `value == false`, nothing allocated, stored bytes untouched.
  Absent key: allocation plus copy, `value == true`.
- `value` is `false` on every error, including `ERROR_CODE_NULL_POINTER`,
  `ERROR_CODE_HASHMAP_FULL` (map unchanged) and
  `ERROR_CODE_HASHMAP_DESTROYED`.
- Typed maps get `fun_hashmap_<K>_<V>_put_if_absent()`, returning `boolResult`,
  from all three macro families.
- `ERROR_CODE_HASHMAP_DESTROYED` (205) is returned by `put`, `put_if_absent`,
  `get`, `contains` and `remove` for a zeroed or destroyed map. The check runs
  before `hash_fn`, which `fun_hashmap_destroy()` clears; `size()` returns 0 and
  `for_each()` is a successful no-op on such a map. A never-created (not
  zero-initialised) map is not detected, so always create or zero-initialise it.
- Typed `_get` wrappers discard the error and return a zero-initialised value, so
  a missing key and an unusable map both read as `0`; call `fun_hashmap_get()`
  when the two must be told apart.
- `DEFINE_HASHMAP_STRING_KEY` hashes the key *pointer* rather than the string it
  points at, so two content-equal `char *` keys stay distinct. For content-keyed
  string maps define `hash_fn`/`equals_fn` that dereference the stored `char *`,
  as shown in `.opencode/skills/fundamental-collections.md`.

See `.opencode/skills/fundamental-collections.md` and `tests/hashmap/test.c`.

### File I/O: the read/write strategies are measured, not incidental

`file` has three read/write paths and they are not interchangeable guesses:

- `FILE_MODE_MMAP` — `arch/file/*/fileReadMmap.c`, `fileWriteMmap.c`
- `FILE_MODE_RING_BASED` — `fileReadRing.c`, `fileWriteRing.c`, `fileAppend.c`
  (one process-wide io_uring, or a Windows IoRing routed by `ring_shared.h`)
- `FILE_MODE_AUTO` — `file_adaptive_choose()` in `arch/file/*/fileAdaptive.h`,
  switching on an EMA: below `FILE_IOPS_DB_THRESHOLD` (50) → mmap, above → ring.
  The state is caller-owned (`FileAdaptiveState`) and must be zero-initialised.

These thresholds are measured results, not tuning guesses. `pread`/`pwrite` were
part of that measurement and **lost**; they are absent from the tree on purpose.
Do not "simplify" the module to a single synchronous `pread`/`ReadFile` engine,
and do not introduce `pread`/`pwrite` as an optimisation, a fallback, a floor or
a "cleaner primitive" without before/after numbers from the same harness,
recorded in the change's `design.md`. A syscall-count argument is not a
measurement — mmap and the ring both beat `pread` here for reasons that do not
show up in one.

Two properties follow from the design and must not be silently changed:

- **No fallback.** If `io_uring_setup` (Linux) or `CreateIoRing` (Windows) is
  refused or unavailable — Docker's default seccomp profile, `io_uring_disabled`,
  Windows builds before 22000 — the operation fails with the platform error. It
  does not degrade to a synchronous path. This is deliberate.
- **Positioned I/O on Windows uses `OVERLAPPED` offsets** (or the ring's
  `fileOffset`), never `SetFilePointerEx` + `ReadFile`: `SetFilePointerEx` moves
  the handle's shared file pointer, so a NULL-`OVERLAPPED` read serves whatever
  position another caller set last. `fileReadStandard.h` is UNREFERENCED and
  must stay that way. `SetFilePointerEx` still works for extending a file before
  `SetEndOfFile`, including on a `FILE_FLAG_OVERLAPPED` handle.

A `FileHandle` that may use either strategy is opened with
`FILE_FLAG_OVERLAPPED`, because `CreateFileMappingW`/`MapViewOfFile` work on such
a handle — measured, not assumed (spike recorded in the issue #18 plan).
Concurrent positioned reads on one handle are therefore safe; only `close` must
not race an in-flight operation.

### File handles: open policy, EOF and the two flush steps

The handle API (`fun_file_open` / `read_at` / `write_at` / `read_whole` /
`flush` / `close`) is the base the one-shot functions now sit on. Invariants that
look accidental but are not:

- **A read open never creates.** Only a write/append open without
  `FUN_FILE_REQUIRE_EXISTING` may create the target; otherwise a missing file
  would turn into an empty one and report `FILE_EOF` instead of
  `FILE_NOT_FOUND`.
- **`FUN_FILE_FOLLOW_LINKS` also accepts non-regular targets.** The one-shot
  wrappers pass it to keep their historical behaviour (including a named-pipe
  read); a flagless open is the strict mode `config` will use.
- **Windows classifies before it truncates.** `TRUNCATE` is applied with
  `SetFilePointerEx(0)` + `SetEndOfFile` after the reparse/directory checks;
  a truncating `CreateFileW` disposition would empty the target before a refused
  symlink open could be refused.
- **`got == 0` is EOF, not an error**, for a known-size target; a short read is
  clamped, not reported as `FILE_EOF`. `read_at` leaves `*got` untouched on
  error.
- **Two flush steps on purpose.** The mmap write strategy calls
  `FlushViewOfFile` before unmapping (view -> file cache); `fun_file_flush`
  issues `fsync` / `FlushFileBuffers` (cache -> storage) only when the caller
  asks for `SYNC`/`FULL`. `ASYNC` performs no flush, which is the documented
  contract.
- **`fun_file_close` may refuse.** It settles the read/write ring registries
  first; a cancelled transfer that still references the handle makes it return
  `FILE_IO_FAILED` and leave the handle open. Retry after a later ring operation
  of the same kind drains the record.
- **New translation unit.** `arch/file/<platform>/fileHandle.c` owns the
  lifecycle, the terminal-poll helper and the Windows ring registries. Every
  build script that compiles `fileRead.c`, `fileWrite.c` or `fileAppend.c` must
  list it too.

### Freestanding Linux runtime invariants

`demos/trace` and `demos/gpt-demo` are built with `-nostdlib -ffreestanding`.
Never drop that linkage: a link failure means a library unit is reaching libc,
not that the demo should start linking a C runtime. Every unit those demos link
must reach the kernel directly:

- The clock lives in `arch/timing/linux-amd64/timing.c` and reads
  `CLOCK_MONOTONIC`/`CLOCK_REALTIME` with syscall 228. Do not call libc
  `clock_gettime`, and do not add `_POSIX_C_SOURCE` to make `<time.h>` visible.
- Thread-local storage lives in `arch/tls/linux-amd64/tls.c`. Hosted builds use
  compiler TLS; freestanding builds have no thread control block, so the arch
  layer owns `%fs`. `arch/startup/linux-amd64/linux.c` installs the main
  thread's block with `arch_prctl(ARCH_SET_FS, ...)`, and
  `arch/thread_pool/linux-amd64/thread_pool.c` installs one block per worker
  with `CLONE_SETTLS`. A freestanding binary that calls `fun_tls_u64_*` must
  link the startup unit. Do not add `__thread`/`_Thread_local` outside
  `arch/tls`.
- `arch/gguf/linux-amd64/mmap.c` and the other freestanding file units use raw
  syscalls. `get_page_size()` in `arch/file/linux-amd64/page_size.h` returns
  the 4 KiB base page in freestanding builds, matching the page size
  `arch/memory/linux-amd64/memory.c` already assumes. Do not add `sysconf`.
- `tests/freestanding` builds one test source with `-nostdlib` on Linux and
  Windows. It is the regression gate for the clock, TLS isolation and the
  thread pool; extend it before changing any of the above.

Demo-specific traps (line endings, executable bits, ignored binaries) live in
`demos/AGENTS.md`, which OpenCode loads on demand when working under `demos/`.

## Code Style Guidelines

### Import Standards

- Include headers as: `#include "..."` (no angle brackets except for system headers)
- Order: local includes first, then external dependencies
- Headers should use guards: `#ifndef LIBRARY_*_H ...`

### Formatting Patterns

- Code formatting: Use `clang-format` with configuration from this repo's `.clang-format`
- Indentation: 4 spaces (soft tabs), tab width 4
- Column limit: 80 characters
- Pointer alignment: `Type *variable` (Right alignment)
- Braces: K&R style with custom formatting

### Type Conventions

- Types start with uppercase: `Memory`, `String`, `FunStream`
- Function parameters use: `typedef` for custom types, `typedef struct` for compound types
- Error types follow `ErrorResult` pattern with `code` and `message` fields
- Return types use `CanReturnError(ActualType)` macro syntax
- Define result types with: `DEFINE_RESULT_TYPE(TypeName)` macro

### Naming Conventions

- All functions start with prefix: `fun_*`
- Functions are fully descriptive: `fun_stream_from_memory` not abbreviated
- Variables are descriptive and readable
- Constants are uppercase with underscores: `ERROR_VALUE`

### Error Handling Patterns

- All error-prone functions return types from `CanReturnError()` macro family
- Check errors with: `fun_error_is_error(result.error)` and `fun_error_is_ok(result.error)`
- Explicit error condition checks in all functions that can fail
- Error codes are positive integers with `ERROR_CODE_*` constants
- Memory failures return with specific memory error codes

### Memory Management

- Caller-allocated memory pattern: functions don't allocate internal memory unless for temporary use
- Allocation managed with: `fun_memory_allocate()` and related functions
- All allocated memory must be freed with: `fun_memory_free()`
- No dynamic allocation in user-facing structures except by design

### String Formatting (MANDATORY)

- NEVER hand-roll number/string formatting (no `append_str`, no manual
  decimal/hex loops, no `sprintf`/`snprintf` in library code).
- Use the string module instead:
  - `fun_string_template("http #{code} ${host}", params, n, out, out_size)`
    with `${key}` for strings, `#{key}` for int64, `%{key}` for double,
    `*{key}` for pointers.
  - `fun_string_from_int(num, base, out, out_size)`,
    `fun_string_from_double(...)`, `fun_string_join(...)`, `fun_string_copy(...)`.
- Any time you're about to build a string byte-by-byte, stop and use
  `fun_string_template` / `fun_string_*`.

### Architecture Principles

- Cross-platform compatibility: No OS-specific logic in library code (only in `/arch` directory)
- Functions must work identically on all platforms
- Platform abstractions go through architecture-specific implementations in `arch/*/` directories  
- All public interfaces located in `include/*/` directories
- Implementation code in `src/*/` directories

### Async Pattern

- Async operations follow `AsyncResult`/`AsyncStatus` for non-blocking work.
  Status values: `ASYNC_PENDING`, `ASYNC_COMPLETED`, `ASYNC_ERROR`.
- The blocking wait is
  `CanReturnError(void) fun_async_await(AsyncResult *result, int timeout_ms)` —
  the timeout argument is **required**: `-1` blocks indefinitely, `0` polls
  once and cancels the operation if it is still pending, `>0` waits that many
  milliseconds.
- It returns `voidResult` and leaves the terminal status in the result. On
  timeout it sets `result->status = ASYNC_ERROR` and
  `result->error = ERROR_RESULT_ASYNC_TIMEOUT`, and the result is then terminal
  — do not poll it again. The poll function receives one final call with the
  timeout error pre-set so it can release what it owns, which is why an
  operation's poll checks `result->error.code == ERROR_CODE_ASYNC_TIMEOUT` at
  entry.
- Byte counts and other outputs come back through caller-supplied out-parameters
  (`size_t *got`), never as the async result type. `ASYNC_COMPLETED` with
  `got == 0` is a valid terminal outcome (EOF); it is not an error.
- `fun_async_await_all(AsyncResult **results, size_t count, int timeout_ms)`
  waits for several results under one wall-clock deadline.
- `ErrorResult fun_async_await_result(AsyncResult result, int timeout_ms)` is the
  by-value form for a freshly created result whose status you never inspect. It
  consumes the result and returns only the error, which keeps one-shot call
  sites to one line. The caller's copy must not be awaited, polled or inspected
  afterwards:
  `if (fun_error_is_error(fun_async_await_result(fun_something(...), -1))) ...`

```c
/* observable result */
AsyncResult result = fun_something(...);
(void)fun_async_await(&result, -1);
if (result.status != ASYNC_COMPLETED) {
	/* result.error carries the cause: operation failure or ASYNC_TIMEOUT */
}

/* one-shot: only the error matters, the result is consumed */
if (fun_error_is_error(fun_async_await_result(fun_something(...), -1))) {
	/* same error codes, no status to inspect */
}
```

### Test Organization

- Test directories follow: `tests/component_name/` structure
- Each directory should have platform-specific build scripts:
  - Windows: `build-windows-amd64.bat`
  - Linux: `build-linux-amd64.sh`
- Tests should include validation for success and error conditions
- **No platform `#ifdef` in shared test sources.** Test code that needs
  OS services (threads, raw sockets, sleep) goes through the arch layer,
  exactly like library code, but test-scoped: the test-only loopback
  peer lives in `tests/test_peer_<platform>.c` behind the
  portable `tests/network_peer.h`, and each platform build
  script compiles its own arch unit. Keep test scaffolding under
  `tests/` — never under the vendored `arch/`, `src/` or `include/`
  trees, which `fundamental-cli` compiles into user projects. Shared
  test files (`tests/http`, `tests/network`) contain no
  `#ifdef _WIN32`, `windows.h`, `pthread.h`, socket types or thread
  calls. `tests/fileRead` (`test.c` / `test_linux.c`) is the older,
  file-scoped example.
- **A suite creates the fixtures it cannot check in.** A scratch lock
  target, a FIFO or a named pipe is created at run time through the
  test-only fixture seam — `tests/file_fixture.h` plus one unit per
  platform (`tests/file_fixture_<platform>.c`) selected by the suite's
  build script — before the first case that uses it, idempotently, and
  removed once no case needs it. Creation never truncates an existing
  fixture and removal succeeds when the path is already gone, so a
  second run and a run that died before its cleanup both pass. The
  units live under `tests/`, are not vendored, and keep shared sources
  free of platform includes and file-descriptor types. Immutable
  reference data may stay checked in. See
  `openspec/specs/test-fixtures/spec.md`.
- Test names start with `test_` and follow function-under-test naming
- Suite/helper entry points define `int cli_main(int argc, const char **argv)`
  and mark unused parameters `(void)argc; (void)argv;`; hosted `main` is rejected
- Include negative tests (expected failures) to verify error handling
- Test output convention (match the existing suites, e.g. `tests/crypto`):
  use the console module + a green check helper, NOT `printf` with
  `ok/FAIL`. Print one `✓ <test_function_name>` line per test:

  ```c
  #include "fundamental/console/console.h"
  #define GREEN_CHECK "\033[0;32m\u2713\033[0m"
  static void expect(int cond, const char *name) {
      if (cond) { fun_console_write(GREEN_CHECK); fun_console_write(" ");
                  fun_console_write_line(name); }
      else      { fun_console_write("FAIL: "); fun_console_write_line(name);
                  g_failures++; }
  }
  ```

  `cli_main(...)` ends with `fun_console_flush(); return g_failures ? 1 : 0;`.
