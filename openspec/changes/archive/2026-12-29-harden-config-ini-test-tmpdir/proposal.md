# Proposal: harden-config-ini-test-tmpdir

## Why

Issue #37: `tests/config/test_ini_write_windows-amd64.c` has a `void`
`plat_make_tmpdir()` that ignores numeric-format, join and directory-creation
failures and can leave the caller's output empty. Callers then ignore the join
result and build a target such as `\app.ini` from the empty directory. Windows
resolves that to the drive root (`C:\app.ini`), which is unwritable for an
unelevated user but would be created or truncated under an elevated account;
cleanup removes nothing. A reproduced run with a 240-character `TEMP`/`TMP`
failed 25 cases after computing that drive-root target. The Linux
`plat_make_tmpdir` helper has the same `void`/ignored-result pattern.

## What Changes

- Make `plat_make_tmpdir` in the two platform INI-write test units
  (`test_ini_write_windows-amd64.c`, `test_ini_write_linux-amd64.c`) return
  explicit success/failure, clear the output on failure when capacity is
  greater than zero, and check every temp-root retrieval, numeric-format, join,
  stale-removal and directory-creation result. On failure it creates no new
  directory; a stale-removal failure reports failure without creating a
  replacement and may leave the pre-existing directory.
  `tests/config/ini_write_fixture_*` helpers
  (`fun_test_ini_write_make_scratch_dir`) are out of scope and unchanged except
  that their callers check results, guard targets and gate cleanup.
- Factor a pure temp-directory path builder per platform: Windows'
  `plat_build_tmpdir_path(temp_root, name, out, out_size)` takes the temp root
  so the probe can exercise a synthetic 240-character root; Linux keeps its
  fixed `/tmp/funi_ini_` prefix. Both builders reject NULL/empty inputs and are
  exercised with overlong names in the probes.
- Add a safe target builder and platform-scoped guard. The builder requires a
  leaf starting with the platform separator and naming one final component;
  it rejects missing/zero-capacity output, empty/root-only/unsafe directories,
  invalid leaves and targets with no named parent component, clearing output
  on failure. The guard rejects empty paths, root-only parents and `.`/`..`
  segments; Windows also rejects bare relative names, drive-relative paths,
  `\\?\`/`\\.\` prefixes and UNC share-root parents, while Linux also rejects
  bare relative names and ambiguous leading `//` roots. All callers check the
  temp-directory, target, secondary path/numeric-format and cleanup setup
  results (including direct `fun_string_from_int` calls and direct
  delete/unlink cleanup of candidate/victim/stale/saved paths) before any
  filesystem or config operation; setup or validation failure is always
  reported as failed, never skipped, with capability skips only after setup
  succeeds. Cleanup removes a created directory even when later target setup
  fails, but only when the directory is safe. `plat_write_text`,
  `plat_read_text` and `plat_forge_config` refuse unsafe targets, with the
  forge refusal executed in the probe and write/read guard placement verified
  by source inspection.
- Add a self-contained probe to each platform run that does not mutate process
  environment, change the working directory or write files. Windows exercises
  a synthetic 240-character temp root; both platforms exercise overlong fixture
  names through the pure builder and real helper, unsafe-target rejection by
  builder/guard/forge, and acceptance of a valid nested target.
- No library code changes, no new build-script sources, no shared test source
  or `ini_write_fixture_*` changes.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `test-fixtures`: adds requirements that the config INI-write
  `plat_make_tmpdir` helper reports setup failure explicitly, that the
  platform-scoped target builder and guard reject unsafe targets, that setup or
  validation failure reports failure rather than skip, that secondary path and
  numeric-format setup is checked, that cleanup of created directories and
  direct deletes/unlinks is gated on successful setup, that write/read/forge
  wrappers refuse unsafe targets, and that the platform suite probes
  unsafe-path failure handling without writing files or mutating the
  environment.

## Impact

- `tests/config/test_ini_write_windows-amd64.c`: `plat_make_tmpdir` return
  contract, pure path builder, safe target builder/guard, checked callers
  (including `test_platform_non_deletable_temp_cleanup` and
  `dacl_swap_prepare`), gated direct cleanup, wrapper guards and probe case.
- `tests/config/test_ini_write_linux-amd64.c`: matching parity helper
  hardening, safe target builder/guard, checked callers, gated direct cleanup,
  wrapper guards and probe case.
- No library sources, public headers, error codes, build scripts, shared test
  sources, `ini_write_fixture_*` helpers or other suites are affected. A long
  `TEMP`/`TMP` still causes affected config cases to fail explicitly and
  safely; that is expected.
