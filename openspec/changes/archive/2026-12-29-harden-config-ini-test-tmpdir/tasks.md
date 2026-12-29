# Tasks

## 1. Windows Config INI-Write Fixture Hardening

- [x] 1.1 In `tests/config/test_ini_write_windows-amd64.c`, extract the pure
  path assembly into
  `static int plat_build_tmpdir_path(const char *temp_root, const char *name,
  char *out, size_t out_size)` and change `plat_make_tmpdir(char *out, size_t
  out_size, const char *name)` to return `int`. Both SHALL clear `out` when
  capacity > 0 on failure, reject NULL/empty inputs (including NULL/empty
  temp_root/name and missing or zero-capacity output), check temp-root
  retrieval in `plat_make_tmpdir`, check `fun_string_from_int` and every
  `plat_join2` result, and return failure with `out` empty on any failure.
  `plat_make_tmpdir` SHALL require `fun_test_ini_write_remove_tree(out)`
  success and then require `fun_test_ini_write_make_dir(out)` success; on
  stale-removal failure it SHALL clear `out` and return 0 without calling
  directory creation (no replacement; a pre-existing stale directory may
  remain). On creation failure it SHALL clear `out` and return 0. Do not change
  `tests/config/ini_write_fixture_*` / `fun_test_ini_write_make_scratch_dir`;
  they are out of scope. Verify by building
  `tests\config\build-windows-amd64.bat` and running `tests\config\test.exe`
  with the default temp root (exit 0), and by inspecting that every failure
  branch (including temp-root retrieval failure and stale-removal failure)
  clears the output, performs no directory creation on failure, and reports
  stale-removal failure without a replacement.
- [x] 1.2 Add `plat_dir_is_safe`, `plat_target_is_safe` and
  `plat_make_target(out, out_size, dir, leaf)` to
  `tests/config/test_ini_write_windows-amd64.c`. Define the leaf contract:
  non-NULL, non-empty, starts with `\` or `/`, contains exactly one non-empty
  final component (no extra separators, not `.`/`..`); bare `app.ini` is
  rejected rather than concatenated. `plat_make_target` SHALL reject missing or
  zero-capacity output, invalid leaves, empty/root-only/unsafe dirs and any
  joined target that is not safe, clearing `out` when capacity > 0 and making
  no filesystem access; the guard has no output buffer. The Windows guard
  SHALL treat `\` and `/` as separators and reject: empty paths; root-only
  directories/parents (`""`, `\`, `/`, `C:\`, `C:`, `\\server\share` root);
  bare relative target names (`app.ini`); `.`/`..` segments and empty
  components; drive-relative forms (`C:app.ini`, `C:temp\app.ini`);
  `\\?\`/`\\.\` prefixes; and UNC share-root parents
  (`\\server\share\app.ini`). It SHALL accept nested targets
  (`C:\temp\funi_ini_probe\app.ini`), named relative directories/targets
  (`scratch\run\app.ini`) and UNC targets with a subdirectory
  (`\\server\share\sub\app.ini`); a single named relative component (for
  example `scratch`) is a safe directory, while bare `app.ini` is rejected as a
  target because it has no parent separator. Make `plat_write_text`,
  `plat_read_text` and `plat_forge_config` refuse an unsafe target before
  opening or mutating anything; `plat_forge_config` SHALL zero `*cfg` before
  the refusal so the caller's `Config` is zeroed. Verify
  `tests\config\build-windows-amd64.bat` builds; acceptance is executable
  `plat_forge_config` refusal in task 2.1 plus source inspection that the
  guard precedes any file open in `plat_write_text` and `plat_read_text` (the
  probe does not call write/read with unsafe paths).
- [x] 1.3 Update every caller in
  `tests/config/test_ini_write_windows-amd64.c` to check the results of
  `plat_make_tmpdir`, `plat_make_target`, every secondary `plat_join2`/
  `plat_join3` (victim, candidate, stale, prefix, saved-file and report-name
  joins) and every direct `fun_string_from_int` call (including the ignored
  stale-temp PID formatting in `test_platform_stale_temp` and expected-name
  formula formatting in naming/collision cases) before any read, write,
  directory creation, forge or config call. Name and update
  `dacl_swap_prepare` explicitly: build target/attacker/saved with checked
  `plat_make_target` (or checked joins plus `plat_target_is_safe`), gate its
  `test_seam_delete_file_utf8(saved)` on the saved path join succeeding and
  being safe, and do not write or configure DACLs unless all three paths
  validated. Track a separate `created` flag from `plat_make_tmpdir` and call
  `fun_test_ini_write_remove_tree(dir)` only when
  `created && plat_dir_is_safe(dir)` (including when target setup fails after
  creation). Gate every direct delete/unlink cleanup call on its own path setup
  succeeding and the path being non-empty and safe: Windows
  `test_seam_delete_file_utf8(cand0)`/`(victim)`/`(stale)`/`(saved)` must not
  run on uninitialized or failed-setup buffers; zero-initialize or clear stack
  path buffers so failed setup never yields an uninitialized path to a removal
  call. Update `test_platform_non_deletable_temp_cleanup` explicitly: it uses
  `fun_test_ini_write_make_scratch_dir` (contract unchanged), tracks `created`
  from its result and checks `plat_make_target`; gate cleanup separately:
  `fun_test_ini_write_remove_tree(dir)` runs when `created &&
  plat_dir_is_safe(dir)` even if target/candidate setup failed,
  `fun_test_ini_write_set_dir_readonly(dir, 0)` runs only when the dir was
  created and is safe, and `fun_test_ini_write_make_alt_dacl(target)` runs only
  when target setup succeeded and `plat_target_is_safe(target)` is true; skip
  all three unconditional calls when their corresponding setup failed.
  Preserve privileged/capability skips only after temp-directory and target
  setup succeeded; report setup or target validation failure as counted failed
  (never skipped) without operating, and propagate setup failure to every
  reported result in multi-report cases. Verify
  `tests\config\build-windows-amd64.bat` builds cleanly and
  `tests\config\test.exe` exits 0 under the default temp root. Then run the
  reproduction: create a 240-character directory under `%TEMP%`, run
  `tests\config\test.exe` with `TEMP` and `TMP` set to it, confirm the affected
  INI-write cases report explicit counted failures (no skips for fixture
  setup), the suite exits non-zero, no `C:\app.ini` was created or modified, no
  operation was attempted on a root-only target, and the probe still passes;
  then remove the long directory. Full matrix belongs to QA.

## 2. Self-Contained Fixture Setup Probes

- [x] 2.1 Add `test_ini_write_win_tmpdir_setup_guard_probe` to
  `tests/config/test_ini_write_windows-amd64.c` and call it from
  `fun_test_ini_write_platform_run`. The probe SHALL not mutate the environment,
  change cwd, write files or make direct filesystem calls: build a synthetic
  240-character temp root and assert `plat_build_tmpdir_path(long_root,
  "probe", out, sizeof(out))` fails with `out[0] == '\0'`; fill 300- and
  1200-character names and assert both fail with cleared output through the
  pure builder `plat_build_tmpdir_path("C:\\t", long_name, out, sizeof(out))`
  and through real `plat_make_tmpdir(out, sizeof(out), long_name)` (the real
  helper reads the temp root via `GetTempPathW` but must return before
  `remove_tree`/`make_dir`, verified by helper contract and source inspection;
  the probe does not directly assert directory absence); assert
  `plat_make_target` rejects missing/zero-capacity output, invalid leaves
  (NULL, `""`, bare `app.ini`, `.`, `..`, `\a\b`), and dirs `""`, `\`, `/`,
  `C:\`, `C:`, `C:temp`, `C:\temp\..` with leaf `\app.ini`, clearing output
  when capacity > 0; assert `plat_target_is_safe` rejects `""`, `\app.ini`,
  `/app.ini`, `C:\app.ini`, `C:app.ini`, `C:temp\app.ini`,
  `C:\temp\..\app.ini`, `\\?\C:\app.ini`, `\\.\C:\app.ini`,
  `\\server\share\app.ini` and bare `app.ini`, and accepts
  `C:\temp\funi_ini_probe\app.ini`, `scratch\run\app.ini` and
  `\\server\share\sub\app.ini`; assert a short root (`C:\t`) with `\app.ini`
  yields a valid safe target; execute `plat_forge_config` refusal with an
  unsafe target (for example `\app.ini`) after setting a `Config` sentinel and
  assert it returns 0 with the `Config` zeroed (no filesystem call); report with
  `fun_test_platform_report("test_ini_write_win_tmpdir_setup_guard_probe",
  ...)`. Verify `tests\config\build-windows-amd64.bat` succeeds and
  `tests\config\test.exe` exits 0 with the probe reported as a passed counted
  case under the default temp root; inspect that the probe makes no direct
  filesystem calls, performs no `plat_write_text`, `plat_read_text`,
  `fun_config_set_ini*` or other filesystem operation on an unsafe path (only
  the `plat_forge_config` refusal touches the caller's `Config`, with no
  filesystem access), and makes no environment mutation or cwd change.
- [x] 2.2 Apply the Linux parity changes in
  `tests/config/test_ini_write_linux-amd64.c`: return `int` from
  `plat_make_tmpdir` with a pure fixed-`/tmp` path builder taking no root
  parameter; explicitly reject NULL/empty name, missing/NULL/zero-capacity
  output and NULL/empty inputs like Windows, clear output when capacity > 0 on
  failure, check every numeric-format/join/removal/creation result
  (stale-removal failure reports failure without a replacement), and do not add
  a temp-root retrieval (`getenv`/`TMPDIR`) call. Add
  `plat_dir_is_safe`/`plat_target_is_safe`/`plat_make_target` with `/` only and
  the `/` leaf contract: reject empty paths, `/`, `/app.ini`, bare relative
  targets, `.`/`..` segments, empty components and ambiguous leading `//`
  roots; accept `/tmp/funi_ini_probe/app.ini` and named relative
  `scratch/run/app.ini`; do not apply Windows drive/UNC rules. Make
  `plat_write_text`/`plat_read_text`/`plat_forge_config` refuse unsafe targets
  (forge zeroes `Config`). Check every caller's setup, secondary joins and
  direct `fun_string_from_int` calls (including stale-temp PID and
  expected-name formula formatting), track a separate `created` flag, remove
  created directories only when `created && plat_dir_is_safe(dir)` (including
  when target setup fails after creation), gate direct `unlink(cand0)`,
  `unlink(path)` and `unlink(stale)` on that path's setup succeeding and the
  path being
  non-empty/safe, and zero-initialize stack path buffers so failed setup never
  passes an uninitialized path to `unlink`. Report setup/validation failure as
  counted failed (never skipped) without operating; keep capability skips only
  after successful setup. Add internal
  `test_ini_write_linux_tmpdir_setup_guard_probe` with the applicable in-memory
  checks: 300- and 1200-character names fail and clear output through both the
  pure builder `plat_build_tmpdir_path(long_name, out, sizeof(out))` and real
  `plat_make_tmpdir` (no directory-creation assertion; helper-contract/source
  inspection); invalid leaves/dirs rejected by `plat_make_target`; guard
  rejects `""`, `/`, `/app.ini`, bare `app.ini`, `/tmp/../app.ini` and
  `//tmp/app.ini` and accepts `/tmp/funi_ini_probe/app.ini` and
  `scratch/run/app.ini`; forge refusal zeroes `Config`; valid
  `/tmp/funi_ini_probe` + `/app.ini` target accepted; no synthetic long temp
  root (Linux uses fixed `/tmp`), no filesystem writes, environment mutation or
  cwd change; wire it into `fun_test_ini_write_platform_run`. Verify on a
  Linux/WSL host by running `tests/config/build-linux-amd64.sh` and
  `tests/config/test` with the default temp root (exit 0, probe reported as a
  passed counted case), and inspect that the return/guard/cleanup contract and
  all callers match the Windows unit and that no banned stdlib call, `getenv`,
  `TMPDIR` read or environment mutation was added. Full matrix belongs to QA.

## 3. Integration Verification

- [x] 3.1 Run the repository format check (`check-format.bat` or
  `./check-format.sh`; it accepts no file arguments and checks all tracked
  `.c`/`.h` files) and the test-stdlib policy gate (`check-test-stdlib.ps1` or
  `./check-test-stdlib.sh`), confirming both pass, then run
  `openspec validate "harden-config-ini-test-tmpdir" --strict` and confirm it
  exits clean with no errors or warnings.

## Workflow follow-up

- QA owns the full platform test matrix, policy/format gates re-run and
  vendored `fundamental-cli` smoke tests.
- Archive the change with `openspec archive harden-config-ini-test-tmpdir`
  after review, QA and security gates are satisfied.
