# Design: harden-config-ini-test-tmpdir

## Context

See `proposal.md` - Why and `specs/test-fixtures/spec.md` for requirements.
Current state that shapes the design:

- `tests/config/test_ini_write_windows-amd64.c` has a `void`
  `plat_make_tmpdir(out, out_size, name)` that obtains the UTF-8 temp root
  (`MAX_PATH * 3 + 1` bytes), formats the PID, joins
  `temp + "funi_ini_" + name + "_" + pid` through three 1024-byte buffers into
  the caller's buffer, then ignores `fun_test_ini_write_remove_tree` and
  `fun_test_ini_write_make_dir`. Early returns can leave `out` empty, and every
  caller ignores its result and ignores the result of
  `plat_join2(target, ..., dir, "\\app.ini")`. With a 240-character `TEMP`,
  the final join into `dir[256]` fails and leaves `dir` empty; joining the empty
  dir with `"\app.ini"` succeeds and renders drive-root `\app.ini`, which Windows
  resolves to `C:\app.ini`. Cleanup calls `remove_tree("")` and removes nothing.
- Most suite cases use `char dir[256]`, `char target[512]` and pass the result
  to `plat_write_text`, `plat_forge_config`, `fun_config_set_ini` and
  `fun_test_ini_write_remove_tree`. Several cases also ignore `plat_join2` /
  `plat_join3` results for victim, candidate, stale, prefix and report-name
  paths, and `test_platform_stale_temp` ignores the direct
  `fun_string_from_int` call for the stale PID on Windows (and Linux) plus
  expected-name formula formatting in naming/collision cases. Direct cleanup
  (`test_seam_delete_file_utf8` on candidates/victims/stale/saved files) can
  run on uninitialized stack buffers after setup failure; `dacl_swap_prepare`
  ignores three joins before writes and the `saved` delete.
- `tests/config/test_ini_write_linux-amd64.c` repeats the same `void`
  `plat_make_tmpdir` with a fixed `/tmp/funi_ini_` prefix and ignored joins,
  so the same empty-dir/root-target pattern exists on Linux (`/app.ini`).
- `tests/config/ini_write_fixture_*` (`fun_test_ini_write_make_scratch_dir`,
  used by `test_platform_non_deletable_temp_cleanup` and shared `test_config.c`
  cases) is a different helper and is out of scope; its existing contract is
  unchanged. Its Windows and Linux callers in the INI-write platform units
  still check its return value, guard the target and gate cleanup.
- Both INI-write files are platform seams compiled by their platform build
  scripts (`build-windows-amd64.bat`, `build-linux-amd64.sh`). They may use
  native OS headers/APIs in the platform seam, but the banned C stdlib
  headers/functions from `scripts/test-stdlib-policy.txt` still apply. No
  shared source is changed, no new unit is added to either build script, and no
  library code is touched.
- The probe must prove the long-temp failure behavior on any machine without
  creating a very long directory, mutating `TEMP`/`TMP` for the process or
  writing files. The pure path-building logic is therefore factored out of
  the filesystem-touching helper and tested directly.

## Goals / Non-Goals

**Goals:**

- Make both `plat_make_tmpdir` helpers return explicit success/failure, clear
  the output when capacity > 0 on every failure, and check temp-root
  retrieval, formatting, joins, stale removal and directory creation; never
  create a new directory on failure, and on stale-removal failure report
  failure without creating a replacement (the pre-existing directory may
  remain).
- Refuse to operate on empty or root-only targets, with a target builder that
  enforces a single-component separator-prefixed leaf and a platform-scoped
  guard rejecting root-only/dot segments and platform-specific unsafe forms;
  refuse unsafe targets in the file/config wrappers as defense in depth.
- Check every setup, secondary join, direct numeric-format and direct
  delete/unlink cleanup result in every platform case before any filesystem or
  config operation; setup failure always reports counted failure (never skip),
  with capability skips only after setup succeeds.
- Add a self-contained probe to each platform run: Windows exercises a
  synthetic 240-character temp root; both platforms exercise overlong fixture
  names through the pure builder and real helper, unsafe-target rejection by
  builder/guard/forge, and acceptance of a valid nested target without mutating
  the environment, changing cwd or writing files.
- Keep the change inside the two platform INI-write test files; no shared
  headers, `ini_write_fixture_*`, build scripts or library changes.

**Non-Goals:**

- No library code, public header, error-code, extended-length (`\\?\`) path or
  long-TEMP support changes (the Windows guard rejects `\\?\`/`\\.\` prefixes).
- No widening of all config fixture buffers: a long `TEMP`/`TMP` may still make
  affected `tests/config` cases report explicit failures. That is a safe
  failure, not a regression.
- No contract changes to `tests/config/ini_write_fixture_*`
  (`fun_test_ini_write_make_scratch_dir`) or `test_config.c` scratch dirs; their
  long-temp failures stay explicit. Only the INI-write platform callers'
  result checks, target guard and cleanup gating are in scope.
- No new test source unit, no environment mutation (`SetEnvironmentVariable`,
  `putenv`, `_putenv`, etc.), no banned stdlib calls, and no writing to drive
  roots or other paths outside the temp fixture during probing or tests.

## Decisions

### D1. Windows `plat_make_tmpdir` split into pure builder and filesystem helper

Add an internal pure builder and change `plat_make_tmpdir` to return `int`:

```c
static int plat_build_tmpdir_path(const char *temp_root, const char *name,
                                  char *out, size_t out_size);
static int plat_make_tmpdir(char *out, size_t out_size, const char *name);
```

`plat_build_tmpdir_path`:

1. Clears `out` when `out != NULL && out_size > 0` and treats missing or
   zero-capacity output as failure.
2. Rejects NULL/empty `temp_root` or `name`.
3. Formats the process ID with `fun_string_from_int` and checks its error.
4. Joins `temp_root`, `"funi_ini_"`, `name`, `"_"`, PID text through the
   existing 1024-byte intermediates with checked `plat_join2` calls. Each join
   clears its own output first, so a failed intermediate or final join leaves
   `out` empty.
5. Returns success only when the final join into `out` succeeded and the
   rendered path is non-empty. It performs no filesystem operation.

`plat_make_tmpdir`:

1. Clears `out` when `out != NULL && out_size > 0`; rejects NULL/zero-capacity
   output up front.
2. Obtains the UTF-8 temp root with `test_seam_get_temp_path_utf8` into
   `MAX_PATH * 3 + 1`; failure clears `out` and returns 0.
3. Calls `plat_build_tmpdir_path(temp, name, out, out_size)`; failure leaves
   `out` empty and returns 0 with no filesystem action (no directory is created
   or removed).
4. Calls `fun_test_ini_write_remove_tree(out)` and requires success (removal
   of an absent path succeeds in the fixture helper); failure clears `out` and
   returns 0 without calling `fun_test_ini_write_make_dir`, so no replacement is
   created even if a pre-existing stale directory could not be removed.
5. Calls `fun_test_ini_write_make_dir(out)`; failure clears `out` and returns
   0, success returns 1 with the created directory path in `out`.

Alternatives considered:

- Keep `void` and rely on `out[0] == '\0'` checks at callers. Rejected: callers
  can forget, and creation failures were silently treated as an empty
  directory.
- Make `plat_make_tmpdir` take the temp root as a parameter to simulate a long
  temp root. Rejected: the filesystem helper must use the process temp root;
  the pure builder already takes the root and is what the Windows probe needs.

### D2. Safe target builder and platform-scoped guard

Add to the Windows unit (Linux parity in D5):

```c
static int plat_dir_is_safe(const char *dir);
static int plat_target_is_safe(const char *path);
static int plat_make_target(char *out, size_t out_size, const char *dir,
                            const char *leaf);
```

Leaf contract for `plat_make_target(out, out_size, dir, leaf)` (both
platforms): `leaf` SHALL be non-NULL, non-empty, begin with the platform
separator (`\` or `/` on Windows; `/` on Linux), and contain exactly one
non-empty final component after that leading separator: no additional
separators and not `.` or `..`. Existing callers pass `"\\app.ini"`,
`"/app.ini"`, `"\\dir.ini"`; a bare leaf `app.ini` is rejected rather than
auto-separated, so `plat_join2` plain concatenation cannot silently render
`dirapp.ini`. Invalid leaves return failure with output cleared when
capacity > 0; the leaf is not passed to `plat_target_is_safe` as a standalone
path.

Root/parent definition for the guard (character-only, no filesystem call and no
path normalization). The guard has no output buffer; the builder clears its
output when capacity > 0 on failure.

- **Windows** (`\` and `/` are separators):
  - Reject empty/NULL paths, any `.` or `..` path segment, empty path
    components, `\\?\` and `\\.\` prefixes, and drive-relative forms (`X:` not
    followed by `\` or `/`: `C:`, `C:app.ini`, `C:temp\app.ini`).
  - Absolute drive `X:\...`/`X:/...`: consume drive+separator as root; require
    at least one named directory component after it for a safe directory
    (`C:\` is unsafe; `C:\temp` is safe). For a target, the parent before the
    last separator must be safe (`C:\app.ini` has parent `C:\` and is
    rejected; `C:\temp\app.ini` is accepted; `C:\temp\..\app.ini` is rejected
    because of `..`).
  - UNC (`\\server\share\...` with either separator): require non-empty
    `server` and `share`; share root itself is unsafe for a directory; require
    at least one named directory component after the share (`\\server\share`
    unsafe; `\\server\share\sub` safe; `\\server\share\app.ini` has share-root
    parent and is rejected; `\\server\share\sub\app.ini` is accepted).
  - Root-relative `\...`/`/...`: consume leading separators as root; require at
    least one named component (`\`/`/` unsafe; `\app.ini` parent is root and
    rejected).
  - Relative paths: require at least one named component and no `.`/`..`
    (`scratch\run` and a single named component such as `scratch` or `app.ini`
    are safe directories). A target requires a separator plus parent portion, so
    bare relative `app.ini` with no separator is rejected as a target, not
    because the name is an unsafe directory. Named-relative
    `scratch\run\app.ini` is accepted.
- **Linux** (`/` is the only separator; backslash is an ordinary character):
  - Reject empty/NULL paths, any `.` or `..` segment, empty path components,
    ambiguous leading `//` roots, and bare relative target names with no
    separator (for a target).
  - Root `/` and targets directly under it (`/app.ini`) are rejected; require
    at least one named component after the root for a directory or parent
    (`/tmp` safe; `/tmp/funi_ini_probe/app.ini` accepted). Relative directories
    with a named component (including a single named component) are safe
    directories; named-relative targets with a separator (`scratch/run/app.ini`)
    are accepted. Windows forms are not special: `scratch\run\app.ini` is a
    single bare relative component and is rejected by the Linux target guard.
- `plat_target_is_safe(path)`: apply the platform rules above, reject a missing
  leaf, empty leaf, or leaf `.`/`..`, and require the portion before the last
  separator to be a safe directory per `plat_dir_is_safe`. This rejects
  `""`, bare `app.ini`, `\app.ini`, `/app.ini`, `C:\app.ini`, `C:app.ini`,
  `C:temp\app.ini`, `C:\temp\..\app.ini`, `\\?\C:\app.ini`, `\\.\C:\app.ini`,
  `\\server\share\app.ini`, `/tmp/../app.ini` and `//tmp/app.ini`; it accepts
  `C:\temp\funi_ini_hook_123\app.ini`, `scratch\run\app.ini`,
  `\\server\share\sub\app.ini`, `/tmp/funi_ini_probe/app.ini` and
  `scratch/run/app.ini`.
- `plat_make_target(out, out_size, dir, leaf)` clears `out` when capacity > 0,
  rejects missing or zero-capacity output, rejects unsafe/empty `dir`, rejects
  any leaf violating the leaf contract, joins with checked `plat_join2`, and
  requires `plat_target_is_safe(out)`. On failure `out` stays empty and it
  returns 0. The guard itself has no output buffer to clear.

Defense in depth: `plat_write_text`, `plat_read_text`, and `plat_forge_config`
reject `!plat_target_is_safe(path)` and return failure before opening or
mutating anything. `plat_forge_config` zeroes `*cfg` first so any refusal
leaves the caller's `Config` zeroed. Acceptance for the wrappers: the probe
executes `plat_forge_config` refusal with an unsafe target (it only writes the
caller's `Config`, no filesystem call), while source inspection confirms the
guard precedes `fun_file_open` in `plat_write_text` and `plat_read_text`; the
probe never calls write/read/config-setting functions with unsafe paths.
Callers must still check setup results; these wrappers are the last barrier
against an accidental root target.

Stale-removal failure is reported and does not create a replacement, but it
does not attempt to remove a pre-existing directory a second way; that
pre-existing directory may remain.

Callers only clean up a directory the helper actually created: keep a separate
boolean from `plat_make_tmpdir` (`created`), and call
`fun_test_ini_write_remove_tree(dir)` only when `created && plat_dir_is_safe(dir)`
is true, never on an empty or unsafe directory. If the helper created the
directory and is safe, and a later target/setup step fails, cleanup still runs.
A path that was created from a temp root containing `..` is unsafe per the
guard and is not passed to removal; the guard is the safety boundary.

Rejected alternative: only rejecting the empty string at each call site.
Rejected: joining an empty dir with `"\\app.ini"` produces a non-empty
root-relative path, so the guard must inspect the parent component, and
centralizing target construction removes the possibility of a new caller
repeating the ignored-join bug.

### D3. Caller updates

Every platform test function in the Windows file changes from
`plat_make_tmpdir(...); plat_join2(target, ...); <unchecked use>` to a separate
created flag and checked setup:

```c
int created = plat_make_tmpdir(dir, sizeof(dir), "hook");
int ok = created && plat_dir_is_safe(dir) &&
         plat_make_target(target, sizeof(target), dir, "\\app.ini");
if (ok)
    ok = <existing setup/assertion chain>;
/* ... */
if (created && plat_dir_is_safe(dir))
    (void)fun_test_ini_write_remove_tree(dir);
```

- Cleanup is keyed on `created && plat_dir_is_safe(dir)`, not `ok`: if
  `plat_make_tmpdir` succeeded (directory exists and is safe) and target or
  later setup failed, the created directory is still removed; if the helper
  failed or its path is unsafe, no cleanup is attempted.
- Every `plat_join2`/`plat_join3`/`plat_make_target` call is checked; secondary
  joins (victim, candidate paths via `fun_test_ini_write_candidate_path`, stale
  temp name, report names, dir prefixes) are folded into `ok` with `&&` before
  being used. `dacl_swap_prepare` is updated explicitly: build
  target/attacker/saved with checked `plat_make_target` (or equivalent checked
  joins plus `plat_target_is_safe`), gate its `test_seam_delete_file_utf8(saved)`
  call on the saved path join succeeding and the path being safe, and do not
  perform writes or DACL setup unless all three paths validated.
- Direct `fun_string_from_int` calls, including the Windows/Linux stale-temp
  PID formatting and expected-name formula formatting, are checked before
  their output is used. Paths that need a directory prefix use checked joins
  and are only used when `ok` is true.
- Direct cleanup calls are gated per path: Windows
  `test_seam_delete_file_utf8(cand0)`/`(victim)`/`(stale)`/`(saved)` and Linux
  `unlink(cand0)`/`(path)`/`(stale)` SHALL run only when that specific path's
  join/builder/setup succeeded and the path is non-empty and safe. Stack path
  buffers SHALL be zero-initialized or cleared on setup failure so a failed
  setup never passes an uninitialized or stale path to delete/unlink.
- Before any `plat_write_text`, directory creation, `fun_config_set_ini*` or
  `plat_forge_config` call, `ok` already includes successful temp-directory and
  safe-target setup. If setup fails, no operation is executed; the function
  proceeds directly to reporting its result(s) as failed.
- Functions with multiple reported results (`collision_retry`/`exhaustion`,
  `non_regular` directory/missing/symlink/fifo, `failure_cleanup` four cases,
  `temp_dacl_from_source` two cases) propagate setup failure to each result they
  would have reported, reporting counted failure without executing the case.
  The privilege-dependent skip in the hidden-DACL/temp-DACL cases is preserved
  only after temp-directory and target setup succeeded; setup failure is a
  failure, not a skip. Symlink/FIFO availability skips similarly occur only
  after setup succeeds (or are reported as failure when setup failed).
- `test_platform_non_deletable_temp_cleanup` uses
  `fun_test_ini_write_make_scratch_dir` (unchanged contract, out of scope)
  returning int; track `created` from that result, check `plat_make_target`
  before using the target, and gate cleanup separately:
  `fun_test_ini_write_remove_tree(dir)` runs whenever `created &&
  plat_dir_is_safe(dir)` (including when target/candidate setup failed after
  directory creation), `fun_test_ini_write_set_dir_readonly(dir, 0)` runs only
  when the dir was created and is safe, and
  `fun_test_ini_write_make_alt_dacl(target)` runs only when the target setup
  succeeded and `plat_target_is_safe(target)` is true. All three unconditional
  calls are skipped when the corresponding setup did not succeed.
- Cleanup for `path_limit` / `dacl_swap` / etc. runs only for created base
  directories (`plat_make_tmpdir` success and safe) and only uses checked
  secondary joins when their results were successful; direct candidate/victim/
  saved deletes follow the per-path gating above.
- Existing report names and per-case report lines are preserved; each platform
  run also reports one added counted probe pass (D4/D5). A long `TEMP` now
  yields explicit counted failed results per affected case with no drive-root
  operation, never skips for fixture setup failure, and exits non-zero.

### D4. Pure-helper probe on Windows

Add `static void test_ini_write_win_tmpdir_setup_guard_probe(int *passed,
int *failed)` called from `fun_test_ini_write_platform_run` (for example before
the fixture cases). It is self-contained, mutates no environment, changes no
cwd and makes no direct filesystem calls or writes:

1. Build a synthetic 240-character temp root string in a local buffer (for
   example `"C:\\"` followed by `'t'` characters, length 240). Call
   `plat_build_tmpdir_path(long_root, "probe", out, sizeof(out))` with
   `out[256]` and assert it returns 0 and `out[0] == '\0'`. This models the
   reproduced 240-character-`TEMP` overflow deterministically on any host.
2. Fill 300-character and 1200-character fixture name buffers. For each name
   call the pure builder
   `plat_build_tmpdir_path("C:\\t", long_name, out, sizeof(out))` and assert it
   returns 0 and clears `out` (no filesystem call). Also call real
   `plat_make_tmpdir(out, sizeof(out), long_name)` with `out` pre-filled with a
   sentinel byte and assert each returns 0 and clears `out`. The 300-character
   name overflows the caller's 256-byte buffer at the final join on a normal
   temp root; the 1200-character name overflows the 1024-byte intermediates
   even on a very short temp root. The probe does not directly assert absence
   of a directory (that would require a filesystem call); acceptance is that
   the helper contract returns failure before `remove_tree`/`make_dir`,
   confirmed by source inspection. Note `plat_make_tmpdir` reads the process
   temp root via `test_seam_get_temp_path_utf8`/`GetTempPathW` (environment
   read, no mutation), so the probe itself makes no direct filesystem call.
3. Builder and guard checks (no filesystem calls):
   - `plat_make_target` with missing/zero-capacity output, or invalid leaves
     NULL/`""`/bare `app.ini`/`.`/`..`/`\a\b`, rejects and clears output when
     capacity > 0.
   - `plat_make_target` with dirs `""`, `"\\"`, `"C:\\"`, `"C:"`, `"C:temp"`,
     `"C:\\temp\\.."` and valid leaf `"\\app.ini"` rejects and clears output.
   - `plat_target_is_safe` rejects `""`, `"\\app.ini"`, `"/app.ini"`,
     `"C:\\app.ini"`, `"C:app.ini"`, `"C:temp\\app.ini"`,
     `"C:\\temp\\..\\app.ini"`, `"\\\\?\\C:\\app.ini"`,
     `"\\\\.\\C:\\app.ini"`, `"\\\\server\\share\\app.ini"` and bare `"app.ini"`.
   - `plat_target_is_safe` accepts `"C:\\temp\\funi_ini_probe\\app.ini"`,
     `"scratch\\run\\app.ini"` and `"\\\\server\\share\\sub\\app.ini"`.
   - Do NOT call `plat_write_text`, `plat_read_text`, `fun_config_set_ini*` or
     any filesystem operation with an unsafe path; the probe tests the pure
     predicate/builder only, so a regression cannot cause a drive-root write.
4. Forge-wrapper refusal check (safe executable acceptance): initialize a
   `Config` with a non-zero sentinel field (for example `ini_path_valid = true`),
   call `plat_forge_config(&cfg, "\\app.ini")`, and assert it returns 0 and the
   `Config` is zeroed. `plat_forge_config` only zeroes/writes the caller's
   `Config`; it performs no filesystem call.
5. Acceptance check: call `plat_build_tmpdir_path("C:\\t", "probe", out,
   sizeof(out))`, assert success with non-empty output, then
   `plat_make_target(target, sizeof(target), out, "\\app.ini")` succeeds and
   `plat_target_is_safe(target)` is true. No directory is created.
6. Report `fun_test_platform_report("test_ini_write_win_tmpdir_setup_guard_
   probe", ok, passed, failed)`.

The probe does not touch `TEMP`/`TMP`, the working directory, or any file; its
only "long temp path" is the in-memory synthetic root passed to the same pure
builder used by `plat_make_tmpdir`. The added case changes the suite's pass
count by one counted probe pass; existing case report names are unchanged.

### D5. Linux parity

Apply the same structure to `tests/config/test_ini_write_linux-amd64.c`:

- Split `plat_build_tmpdir_path(const char *name, char *out, size_t
  out_size)` (fixed `/tmp/funi_ini_` prefix, checked PID formatting and joins
  into the 512-byte intermediates, clears `out` when capacity > 0 on failure)
  from `int plat_make_tmpdir(char *out, size_t out_size, const char *name)`.
  Reject NULL/empty `name`, missing/NULL/zero-capacity output and NULL/empty
  inputs explicitly like Windows (the fixed `/tmp` root needs no retrieval
  call, and no `getenv`/`TMPDIR` read is added); check every join/format result,
  require `remove_tree` success (stale-removal failure reports failure without a
  replacement and clears `out`), then require `make_dir` success, clearing `out`
  and returning 0 on any failure.
- Add `plat_dir_is_safe`, `plat_target_is_safe` with `/` only: reject empty
  paths, `/`, `/app.ini`, bare relative targets, `.`/`..` segments, empty
  components and ambiguous leading `//` roots; accept nested
  `/tmp/funi_ini_probe/app.ini` and named relative `scratch/run/app.ini`; do not
  apply Windows drive/UNC rules. Add `plat_make_target` with the same leaf
  contract using `/` as the required leading separator. Make `plat_write_text`,
  `plat_read_text` and `plat_forge_config` refuse unsafe targets; forge zeroes
  `Config` before refusal.
- Update every Linux caller to check `plat_make_tmpdir`, `plat_make_target`,
  secondary `plat_join2`/`plat_join3` and direct `fun_string_from_int` results
  before operations. Gate direct `unlink(cand0)`/`unlink(path)`/`unlink(stale)`
  cleanup on that path's setup succeeding and the path being non-empty/safe,
  and zero-initialize stack path buffers so failed setup never passes an
  uninitialized path to `unlink`. Track a separate `created` flag and clean up
  only when `created && plat_dir_is_safe(dir)` (including when later target
  setup fails). Report setup/validation failures as counted failed results,
  never skips; capability skips remain only after successful setup. Add no
  `getenv`/`TMPDIR` read and no environment mutation.
- Add `test_ini_write_linux_tmpdir_setup_guard_probe` with the applicable safe
  in-memory checks: 300- and 1200-character names fail and clear output through
  both the pure builder `plat_build_tmpdir_path(long_name, out, sizeof(out))`
  and real `plat_make_tmpdir` (helper-contract/source-inspection criterion for
  no directory creation; the fixed `/tmp` helper does no root retrieval);
  invalid leaves and dirs rejected by `plat_make_target`; guard rejects empty,
  `/`, `/app.ini`, bare relative `app.ini`, `/tmp/../app.ini` and
  `//tmp/app.ini` while accepting `/tmp/funi_ini_probe/app.ini` and
  `scratch/run/app.ini`; `plat_forge_config` refuses an unsafe target and zeroes
  `Config`; a valid `/tmp/funi_ini_probe` + `/app.ini` target is accepted.
  Report it as one counted pass from `fun_test_ini_write_platform_run` without
  filesystem writes, environment mutation or cwd change.

Linux parity is cheap because the helper and callers mirror the Windows file;
no shared header or build script edit is needed because the probe is internal
to each platform unit.

### D6. Source-policy and verification constraints

- Changes stay in the two existing platform seam files. Windows may use Win32
  APIs already included; both files may use the existing POSIX headers on
  Linux. No banned C stdlib function/header (for example `strlen`, `strcpy`,
  `memset`, `sprintf`, `getenv`) is introduced; use `fun_string_length`,
  `fun_memory_copy`, library joins and direct loops. No platform `#ifdef` or
  shared-source changes.
- No build script changes: the probe and helpers are static in the already
  compiled platform units. Run `check-format.bat` (or `./check-format.sh`),
  which takes no file arguments and checks all tracked `.c`/`.h` files.
- Verification includes the Windows `tests/config` build and run
  (`tests\config\build-windows-amd64.bat`, `tests\config\test.exe`) with the
  default temp root (exit 0, probe counted pass) and with a 240-character
  `TEMP`/`TMP` (affected INI-write cases report explicit counted failures, never
  skip, suite exits non-zero, no drive-root `app.ini` created, probe still
  passes). It also includes the Linux `tests/config` build and run
  (`./tests/config/build-linux-amd64.sh`, `./tests/config/test`) on a Linux/WSL
  host with the default temp root (exit 0, probe counted pass), per tasks 2.2.
  Run the test-stdlib policy gate and
  `openspec validate "harden-config-ini-test-tmpdir" --strict`. Full platform
  matrix and vendoring belong to QA.

## Risks / Trade-offs

- [A long `TEMP`/`TMP` still causes config cases to fail] -> Expected and safe:
  affected INI-write cases now report explicit counted failures (never skips)
  without performing any operation on an empty/root-only target; unrelated
  config scratch-dir cases also fail safely. No attempt is made to widen every
  fixture buffer here.
- [A caller forgets to check a secondary join, direct format or direct cleanup]
  -> All joins/formatting feeding operations or cleanup are checked and folded
  into `ok`; direct deletes/unlinks and buffer init are gated per path;
  `plat_write_text`, `plat_read_text` and `plat_forge_config` refuse unsafe
  targets as a last barrier, and cleanup only runs for created safe directories.
- [Probe regression test itself touching drive root] -> The probe never calls a
  write/read/config-setting/filesystem helper with an unsafe path; it only calls
  pure predicates/builders with synthetic strings, executes only
  `plat_forge_config` refusal (caller `Config` only), and uses real
  `plat_make_tmpdir` only with an overlong name that fails before any filesystem
  call by contract/source inspection.
- [Synthetic long root does not match real temp-root formatting] -> The Windows
  probe calls the same `plat_build_tmpdir_path` used by the real helper, with a
  240-character root matching the reproduction; both probes call the pure
  builder and real helper with 300/1200-character names; Linux keeps its fixed
  `/tmp` prefix and has no synthetic root.
- [Guard rejects a legitimate test target or accepts a bad leaf] -> The builder
  enforces separator-prefixed single-component leaves; the guard requires a
  named parent component and rejects only dangerous forms (root-only, bare
  target, dot segments, Windows drive-relative/device/UNC share root, Linux
  leading `//`). Valid fixtures are nested under
  `temp/funi_ini_<name>_<pid>`; the near-limit path-limit target remains nested
  under its created base.
- [Guard is character-only] -> It does not resolve symlinks/junctions or
  filesystem normalization; it syntactically rejects the root-equivalent forms
  in the requirements. Extended-length paths remain a non-goal.
- [Stale directory remains after failed removal] -> Accepted and documented: the
  helper reports failure and creates no replacement; it does not remove the
  pre-existing directory another way.
- [Cleanup of a created fixture with an unsafe temp root] -> Cleanup gate is
  `created && plat_dir_is_safe(dir)`, so an unsafe path is never passed to
  removal; a created safe directory is still removed when later target setup
  fails.
- [Linux parity diverges] -> Mirror the same helper/guard/probe contract and
  update every Linux caller in the same change; tasks 2.2 includes Linux
  compile/run before QA, and QA runs the full matrix.

## Migration Plan

- Update both platform INI-write test files together; no data migration, no
  public API change and no build-script edit.
- Rollback: revert the two test files and the spec delta; library and other
  suites are unaffected.
- Archive with `openspec archive harden-config-ini-test-tmpdir` after review,
  QA and security gates; QA owns full platform matrix, policy gates and
  vendored smoke test.
