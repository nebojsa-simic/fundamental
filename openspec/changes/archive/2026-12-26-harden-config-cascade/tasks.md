# Tasks

## 1. Error Code, Internal Headers and Seams

- [x] 1.1 In `include/fundamental/error/error.h`, add
  `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED 226` after the existing config codes and
  the matching `ERROR_RESULT_CONFIG_ENV_LOOKUP_FAILED` static with a non-NULL
  message; change `ERROR_RESULT_CONFIG_INVALID_APP_NAME`'s message to
  `"Invalid application name"` so it covers empty and overlong names. Verify
  226 is unused elsewhere (`git grep` for the symbol and nearby codes), the
  static messages are non-NULL, and the header compiles.
- [x] 1.2 Add `src/config/configPlatformEnv.h` (guard
  `LIBRARY_CONFIG_PLATFORM_ENV_H`) whose only include is `<stddef.h>` for
  `size_t`, defining `FunPlatformEnvStatus` (`FUN_PLATFORM_ENV_FOUND`,
  `FUN_PLATFORM_ENV_NOT_FOUND`, `FUN_PLATFORM_ENV_TOO_SMALL`,
  `FUN_PLATFORM_ENV_ERROR`) and
  `FunPlatformEnvStatus fun_platform_env_lookup(const char *name, char *out_buf,
  size_t buf_size, size_t *out_len);` with the D1 contract comments (found
  length excludes NUL; too-small required size includes NUL; argument
  violations and platform failures are `ERROR`; `*out_len = 0` on error). Verify
  with `gcc -Iinclude -fsyntax-only -x c src/config/configPlatformEnv.h` and
  that no stdlib headers besides `<stddef.h>` are included.
- [x] 1.3 Add the remaining internal headers with guards and same-directory
  includes:
  - `src/config/configEnvLookup.h`: `FunConfigEnvLookupFn`,
    `FunConfigAllocFn`, `FunConfigEnvLookup` (`lookup` + `context` only),
    `fun_config_env_lookup_value()`,
    `fun_config_env_lookup_value_with_alloc()`, and
    `fun_config_build_env_name()` per D4.
  - `src/config/configEnvStream.h`: `FunConfigEnvReadFn` and
    `fun_config_env_stream_lookup()` per D8.
  - `src/config/configInternal.h`: `FunConfigExeDirFn`, `FunConfigCliParseFn`,
    `FunConfigInitOps` (including `get_exe_dir`/`exe_dir_context`),
    `fun_config_init_with_ops()` per D6.
  - `src/config/cliParser.h`: `fun_cli_parse_args(int argc, const char **argv,
    HashMap *out_pairs)`.
  Document the include convention: sources in `src/config/` include these by
  basename, `arch/config/{linux,windows}-amd64/env.c` include
  `../../../src/config/configPlatformEnv.h` (Linux also
  `../../../src/config/configEnvStream.h`), and `tests/config/*.c` include
  `../../src/config/<header>.h`. Verify each header compiles standalone with
  `gcc -Iinclude -fsyntax-only -x c <header>` and that no build script needs
  a new file.

## 2. Config Core Ownership, Cascade, Identity, Seams and Shared Tests

- [x] 2.1 In `include/fundamental/config/config.h`, remove
  `CONFIG_CLI_POOL_SIZE`, `CONFIG_ENV_POOL_SIZE` and all `cli_pool*` /
  `env_pool*` fields, documenting that `Config` is opaque, its layout changed,
  and callers must recompile. In `src/config/config.c`, remove pool
  allocation/free from `fun_config_init()` / `fun_config_destroy()`, generalise
  `config_ini_entry_free()` into a string-entry freer, and for each valid
  `cli_map`, `ini_map`, `env_map` whose `key_size`/`value_size` are
  `sizeof(char *)`, walk it with the freer before `fun_hashmap_destroy()`.
  Verify no pool field/macro identifiers remain in config-owned paths
  (`git grep -n "cli_pool\|env_pool\|_POOL_SIZE" -- include/fundamental/config/config.h src/config arch/config`
  finds no config-owned matches).
- [x] 2.2 Rewrite `src/config/cliParser.c` and its `cliParser.h` declaration per
  D3: new signature `ErrorResult fun_cli_parse_args(int argc, const char **argv,
  HashMap *out_pairs)`, remove pool helpers, allocate exact-size key and
  quote-stripped value copies with `fun_memory_allocate()`, check every
  allocation and `fun_hashmap_get()`/`fun_hashmap_put()` result, free the
  replaced value and unused new key on duplicate override, and free the
  argument's copies on any error. In `src/config/config.c`, include
  `"cliParser.h"`, `"configPlatformEnv.h"`, `"configEnvLookup.h"`,
  `"configInternal.h"` and remove the old `fun_platform_env_lookup` and
  `fun_cli_parse_args` forward declarations. Add
  `#include "../../src/config/cliParser.h"` to
  `tests/config/test_config.c` for the parser tests in task 2.7. Verify
  `gcc -Iinclude -fsyntax-only src/config/cliParser.c` succeeds and
  leak/error tests 2.7/2.8 exercise the parser paths.
- [x] 2.3 In `src/config/config.c`, implement D4: non-static
  `fun_config_env_lookup_value()` with the 1024-byte initial stack buffer,
  `TOO_SMALL` exact allocation retry, 4-attempt bound, validation
  `len == 0 || len <= capacity || len > SIZE_MAX - 1` -> 226, allocation
  failure propagation, and 226 mapping for `ERROR`/unknown status; production
  adapter over `fun_platform_env_lookup`. Ensure the previous temporary heap
  buffer is freed on every exit path (success, malformed `FOUND`, invalid
  `TOO_SMALL`, allocation failure including when a later retry's allocation
  fails, `ERROR`/unknown, exhaustion). Implement non-static
  `fun_config_build_env_name()` with injectable `FunConfigAllocFn` and
  production `fun_memory_allocate` adapter, no 512-byte truncation. Rewrite
  `config_cascade_lookup()` to return `ErrorResult` plus out value using these
  helpers and owned `env_map` insertion via `fun_hashmap_put_if_absent()`;
  when the OWNED value copy returned by `fun_config_env_lookup_value()` is to
  be cached, if allocating `key_copy` fails, free the value copy before
  returning the allocation error; on map insertion error/duplicate free both
  copies; when `ini_map_valid` is false or every source misses, return
  `ERROR_RESULT_CONFIG_KEY_NOT_FOUND`. Update `fun_config_get_string()`,
  `fun_config_get_int()`, `fun_config_get_bool()` (lookup errors leave value
  `NULL`/`0`/`false`), `fun_config_has()` (missing key false/no error, other
  error false+error), and keep `fun_config_get_*_or_default()` replacing
  defaults only on `ERROR_CODE_CONFIG_KEY_NOT_FOUND`. Clear
  `fun_config_env_lookup_value()` out-parameters independently before argument
  validation/early returns (`out_value` non-NULL -> `NULL`; `out_found`
  non-NULL -> `false`), hit final-attempt `TOO_SMALL` without allocating and
  return 226. Implement `fun_config_env_lookup_value_with_alloc(..., alloc,
  context)` with the injected `FunConfigAllocFn` used for both temporary retry
  buffers and the owned `FOUND` copy; make `fun_config_env_lookup_value()` the
  production wrapper delegating to it with a `fun_memory_allocate` adapter and
  NULL context (`FunConfigEnvLookup` has only `lookup` and `context`; no
  allocator fields). Verify `gcc -Iinclude -fsyntax-only src/config/config.c`
  succeeds once 2.4 is in place and the shared tests in 2.7/2.8 cover these
  paths.
- [x] 2.4 In `src/config/config.c`, implement D6: reject explicit app names
  with `strlen >= CONFIG_APP_NAME_MAX` with
  `ERROR_RESULT_CONFIG_INVALID_APP_NAME`; rewrite identity resolution to use
  `fun_config_env_lookup_value(ops.env_lookup, "FUNDAMENTAL_APP_NAME", ...)`,
  propagate lookup/allocation errors, fall back to argv on empty value or
  NOT_FOUND, reject overlong env/argv names without truncation; make
  `config_identity_from_argv()` reject overlong stripped basenames and judge
  the length after directory and `.exe` stripping without clamping to
  `out_size - 1` before stripping (so a 255-byte basename + `.exe`, 259 raw
  bytes, is accepted). Guard `out` first: if `out == NULL || out_size == 0`
  return no identity/`ERROR_RESULT_NO_ERROR` without writing through `out`;
  only with valid `out` and `out_size > 0` set `out[0] = '\0'`, then treat
  `arg0 == NULL/empty` or `out_size < 2` as no identity. Implement the portable
  INI path limits: define
  `CONFIG_INI_FILENAME_MAX 255` and `CONFIG_INI_PATH_MAX 260` in `config.h`;
  compute from the raw executable-directory string returned by the platform
  helper (not a rendered `Path`, because Windows `Path` rendering can strip
  `C:`/UNC prefixes): `dir_len = strlen(exe_dir)`, `sep = 0` when
  `dir_len > 0` and `exe_dir[dir_len - 1]` is `/` or `\` else `1`,
  `filename_len = strlen(effective_name) + 4`, and
  `raw_len = dir_len + sep + filename_len` before any
  `fun_path_from_cstr()`/`fun_path_join()`/`fun_path_to_string()` or
  normalization/capture of `ini_path_buf`; when `filename_len > 255` OR
  `raw_len >= 260` OR `exe_dir` is empty OR the app name is not a single
  component, skip INI loading and path capture: initialize successfully with
  `ini_path_valid == false` and `ini_path_buf[0] == '\0'`, treat INI as absent,
  and never return `PATH_TOO_LONG`/`FILE_IO_FAILED` for this case. Normal short names below both limits load INI as before. Add
  `FunConfigInitOps.get_exe_dir`/`exe_dir_context`: if non-NULL use the
  callback, else default to a production adapter over
  `fun_platform_get_executable_dir()`. Add `fun_config_init_with_ops()`
  containing the init body, using `ops.env_lookup` for identity and
  `ops.cli_parse(argc, argv, &cfg->cli_map, ops.cli_context)` for CLI parsing
  with `goto fail` on error (fail runs `fun_config_destroy()` and zeroes the
  Config, freeing entries an injected parser may have inserted); when
  `argc > 0 && argv` and `ops.cli_parse == NULL`, fail with
  `ERROR_RESULT_NULL_POINTER`; public `fun_config_init()` delegates with
  production adapters. Update the old 519-char app-name test
  (`test_config_set_ini_without_ini_path`) to assert overlong rejection while
  path-safety remains in `test_config_set_ini_rejects_path_app_name`. Verify
  syntax compile and identity/init/path-limit tests in 2.7/2.8.
- [x] 2.5 Update documentation comments in
  `include/fundamental/config/config.h` per D9 (lossless env/CLI storage up to
  platform limits, no 1024-byte/64 KiB env truncation, app-name bound
  `< CONFIG_APP_NAME_MAX`, the portable INI path limits
  (`CONFIG_INI_FILENAME_MAX` 255 and `CONFIG_INI_PATH_MAX` 260: filename >255
  bytes or raw concatenated full path `strlen(exe_dir) + separator (unless
  exe_dir ends in / or \) + strlen(app_name) + 4` >=260 bytes, computed before
  `Path` parsing/rendering/normalization and explicitly not from the rendered
  Path string, skips INI loading/path capture, leaves `ini_path_valid`
  false/empty buffer and makes `fun_config_set_ini()` return
  `CONFIG_INI_NOT_FOUND`), full-length env names, getter/has/or_default and
  `fun_config_init` error codes, remove the stale `fun_config_set_ini()`
  silent-truncation paragraph) and update `.opencode/skills/fundamental-config.md`
  with the app-name bound, portable INI path limits, env error propagation,
  `*_or_default` behavior, and lossless lookup notes. Verify the stale wording
  is gone with
  `git grep -n "truncated on Linux\|lookup buffer is truncated\|first 64 KiB of the process environment\|Value limits are silent\|Pool for CLI\|Pool for env" -- include/fundamental/config/config.h .opencode/skills/fundamental-config.md`
  (no matches), and that the new bounds/errors/portable path-limit behavior
  are documented.
- [x] 2.6 Fix the mock-environment helper in `tests/config/test_config.c` per
  the design Context: do **not** use `fun_string_template()` or
  `fun_string_copy()` to build entries (they cap `${...}` and copies at 256
  bytes); assemble `key=value` manually with `memcpy`/`snprintf`/length checks
  into per-slot storage of at least 4096 bytes per slot with enough slots for
  12 x ~900-byte plus 2000-byte values and long transformed env names, check
  bounds before writing, lift the storage index to file scope, and reset
  `mock_env_count`, the terminator, and the storage index in
  `init_mock_env()`. Verify the helper compiles and the 900/2000-byte and long
  env-name mock values round-trip in the tests of 2.7.
- [x] 2.7 Add shared state/storage/CLI/identity/cascade tests in
  `tests/config/test_config.c` (include relative
  `../../src/config/cliParser.h`) and register them in `main()`:
  `test_config_env_pool_pressure_uses_env_not_ini` (12 x ~900-byte env keys,
  target env vs INI fixture), `test_config_cli_pool_pressure_keeps_target`
  (12 x ~900-byte `--config:` args + target vs INI fixture),
  `test_config_long_env_value_not_truncated` (2000-byte env value),
  `test_config_long_cli_value_not_truncated` (2000-byte and >8192-byte CLI
  values), `test_config_cli_duplicate_override_ownership` (first/second value,
  replacement freed), `test_config_destroy_releases_cli_and_env_storage`
  (populate CLI + env cache, lookup, destroy returns success),
  `test_config_cli_parse_args_unusable_map_frees_copies` (calls
  `fun_cli_parse_args()` with a zeroed `HashMap`, expects
  `ERROR_CODE_HASHMAP_DESTROYED` and freed copies under leak check),
  `test_config_app_name_bounds` (explicit 255 accepted with its full
  transformed environment prefix observable through a mock env lookup, 256
  rejected, empty rejected),
  `test_config_identity_env_bounds` (255 accepted, 256 rejected as invalid app
  name not argv fallback, 2000-byte value rejected as invalid app name not 226,
  empty value falls through to argv basename),
  `test_config_identity_argv_bounds` (255-char basename + `.exe` with 259 raw
  chars accepted and its full environment prefix observable; 256-char basename
  + `.exe` rejected; overlong basename without `.exe` rejected),
  `test_config_ini_path_limit_raw_boundary` (with injected `get_exe_dir`:
  exe_dir ending in a trailing `/` or `\` uses `sep = 0` and computes the same
  boundary — raw_len 260 skips / 259 captures; empty exe_dir skips with
  `ini_path_valid == false`, `ini_path_buf[0] == '\0'`, env prefix working and
  `set_ini` -> `CONFIG_INI_NOT_FOUND`; filename_len 255 (251-byte app name)
  with raw path <260 captures `ini_path_valid == true`; filename_len 256 skips
  even when raw path <260),
  `test_config_app_name_filename_bound` (include relative `configInternal.h`;
  short normal app name loads its INI fixture and exposes the pair; 252-byte
  and 255-byte app names initialize successfully with full env-prefix lookups
  and `ini_path_valid == false`, `ini_path_buf[0] == '\0'`, set_ini returns
  `CONFIG_INI_NOT_FOUND`, not `PATH_TOO_LONG`/`FILE_IO_FAILED`; using
  `fun_config_init_with_ops()` with an injected `get_exe_dir` callback and a
  synthetic deep directory: raw concatenated full path length
  `strlen(exe_dir) + sep + strlen(app_name) + 4` >=260 bytes (using the raw
  callback string, not any rendered `Path`) with a short app name (component
  <=255) initializes successfully, env prefix works, `ini_path_valid == false`,
  `ini_path_buf[0] == '\0'`, set_ini returns `CONFIG_INI_NOT_FOUND`, and raw
  length 259 captures `ini_path_valid == true` without failing init; pass
  explicit `app_name` or a non-NULL no-op `cli_parse` when passing
  argc>0/argv),
  `test_config_long_transformed_env_name` (>512-byte full name matched in full;
  only 511-byte truncated prefix defined -> not matched, INI/KEY_NOT_FOUND),
  `test_config_cascade_error_propagation_uses_lookup_error` (forged Config
  built with `fun_hashmap_create(sizeof(char *), sizeof(char *), ...)` for a
  valid empty CLI map and an INI map holding owned key/value copies, non-empty
  `app_name_buf`, and `env_map_valid = true` with a zeroed `env_map`:
  `get_string`/`get_int`/`get_bool` return 205 with no value and no INI
  fallback, `fun_config_has()` false+205, all `*_or_default()` return 205 not
  defaults; this verifies getter propagation while 2.8 verifies the 226
  mapping as the logical composition), `test_config_cascade_cli_short_circuits_env_error`
  (same forged Config with CLI key returns CLI value success),
  `test_config_or_default_keeps_parse_error` (invalid int/bool return
  `ERROR_CODE_CONFIG_PARSE_ERROR`, not default, and assert the failure values
  are exactly `0` for `int64_tResult.value` and `false` for
  `boolResult.value`),
  `test_config_set_ini_without_ini_path` acting on a Config with no INI path
  (zeroed Config / skipped-INI Config with `ini_path_valid == false`) returning
  `ERROR_CODE_CONFIG_INI_NOT_FOUND` and creating no file (overlong 519-char
  rejection remains covered by `test_config_app_name_bounds`). Also verify the
  existing Initialize/Reject-empty/Reject-NULL initialization tests still pass.
  Verify syntax and run after groups 3/4; leak coverage is task 4.4.
- [x] 2.8 Add shared seam/fault tests in `tests/config/test_config.c` (include
  relative `configEnvLookup.h`, `configInternal.h`) and register them in
  `main()`. Zero-initialise every `FunConfigInitOps` and its `env_lookup`
  (`lookup` + `context` only). Lookup allocation-failure tests call
  `fun_config_env_lookup_value_with_alloc()` with an injected allocator to fail
  the temporary retry buffer or the owned copy; production-style tests call
  `fun_config_env_lookup_value()`. For every
  `fun_config_init_with_ops()` test passing `argc > 0` and non-NULL `argv`,
  supply a non-NULL `ops.cli_parse` (a no-op returning
  `ERROR_RESULT_NO_ERROR` unless testing CLI failure), otherwise D6 returns
  `ERROR_RESULT_NULL_POINTER`. Tests:
  `test_config_env_lookup_value_retries_too_small_then_found` (fake callback
  returns `TOO_SMALL` required **2048** on attempt 1 — above the 1024 initial
  capacity — then `FOUND` 10 bytes on attempt 2; checks 2 attempts, copy
  content, owned free),
  `test_config_env_lookup_value_retry_bound_exhausted` (always `TOO_SMALL`
  with required sizes > current capacity growing; checks exactly 4 attempts and
  `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED`),
  `test_config_env_lookup_value_final_attempt_too_small_226` (attempts 1-3
  `TOO_SMALL` with growing required sizes then attempt 4 `TOO_SMALL` with
  `SIZE_MAX - 1`, called through `fun_config_env_lookup_value_with_alloc()`;
  expects 226, no allocation/resize attempted on the final attempt — counting
  allocator confirms only 3 allocations — and heap buffer freed under leak
  check),
  `test_config_env_lookup_value_platform_error_maps_226` (`ERROR` callback ->
  226), `test_config_env_lookup_value_unknown_status_maps_226` (after retry,
  callback returns an unknown status such as `(FunPlatformEnvStatus)99` -> 226
  and heap freed),
  `test_config_env_lookup_value_invalid_required_sizes` (required 0,
  `<= capacity`, and `SIZE_MAX` -> 226),
  `test_config_env_lookup_value_invalid_out_params_cleared` (for invalid
  `lookup.lookup == NULL`, `env_name == NULL`, `out_value == NULL`,
  `out_found == NULL`: returns `ERROR_RESULT_NULL_POINTER` and clears each
  non-NULL out-parameter independently before validation/early return —
  non-NULL `out_value` becomes NULL even when `out_found` is NULL and vice
  versa),
  `test_config_env_lookup_value_malformed_found` (FOUND with `len >= capacity`
  and FOUND with `len < capacity` but `buf[len] != '\0'` after a retry buffer
  allocation -> 226 and heap freed),
  `test_config_env_lookup_value_not_found` (`NOT_FOUND` -> success/not found),
  `test_config_env_lookup_value_allocation_failure_propagates` (`TOO_SMALL`
  required `SIZE_MAX - 1` on attempt 1 via
  `fun_config_env_lookup_value_with_alloc()` -> allocation error, not 226, no
  value),
  `test_config_env_lookup_value_second_allocation_failure_frees_buffer`
  (sequence `TOO_SMALL` required 2048 on attempt 1 then `TOO_SMALL` required
  `SIZE_MAX - 1` on attempt 2 via `fun_config_env_lookup_value_with_alloc()`
  -> allocation error and the attempt-1 heap buffer is freed; leak verified by
  task 4.4),
  `test_config_env_lookup_value_owned_copy_allocation_failure` (injected
  allocator passed to `fun_config_env_lookup_value_with_alloc()` succeeds for
  the retry buffer then fails the owned-copy allocation after `FOUND` ->
  allocation error not 226, heap buffer freed, out cleared),
  `test_config_env_lookup_value_heap_cleanup_after_retry` (after a successful
  attempt-1 heap buffer allocation, attempt 2 returns each of NOT_FOUND,
  ERROR, malformed FOUND, and invalid TOO_SMALL (0 / <=capacity / SIZE_MAX);
  expects the corresponding success-not-found/226 result with the heap buffer
  freed, verified by task 4.4 leak check),
  `test_config_init_with_ops_null_cli_parse_rejected` (`argc > 0` with non-NULL
  `argv`, explicit app_name, zero-initialised ops with `cli_parse == NULL` ->
  result error `ERROR_CODE_NULL_POINTER` and zeroed Config),
  `test_config_build_env_name_allocation_failure` (injected allocator returns
  an allocation error -> error propagated, `out_name == NULL`),
  `test_config_init_with_ops_env_lookup_error` (fake `env_lookup` returns
  `ERROR`, then always `TOO_SMALL` > capacity; `fun_config_init_with_ops()`
  with NULL app_name, valid argv, and no-op `cli_parse` returns
  `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED` and zeroed Config),
  `test_config_init_with_ops_identity_allocation_failure` (fake `env_lookup`
  returns `TOO_SMALL` required `SIZE_MAX - 1`; with no-op `cli_parse` init
  returns allocation error, zeroed Config),
  `test_config_init_with_ops_cli_parser_error` (fake `cli_parse` allocates
  owned key/value copies with `fun_memory_allocate()`, inserts them into
  `out_pairs` with `fun_hashmap_put()`, then returns an injected error such as
  `fun_error_result(ERROR_CODE_HASHMAP_FULL, ...)`; init returns that error and
  zeroed Config; task 4.4 leak check proves the inserted entries were freed),
  `test_config_init_with_ops_env_not_found_falls_back_to_argv` (fake
  `env_lookup` `NOT_FOUND`, valid argv, no-op `cli_parse` resolves basename and
  succeeds). Linux stream-parser EOF-in-value and single-character-name tests
  are specified in task 4.2. Verify syntax and run on Windows and Linux after
  groups 3/4.

## 3. Windows Platform Lookup and Tests

- [x] 3.1 Implement D7 in `arch/config/windows-amd64/env.c` with relative
  `#include "../../../src/config/configPlatformEnv.h"`: new signature/statuses,
  argument validation before any environment access including the mock envp
  branch, mock `envp` scan with exact `TOO_SMALL` required size and `NOT_FOUND`,
  real path using `GetEnvironmentVariableA(name, NULL, 0)` sizing (empty
  `needed == 1` or 0 with `ERROR_SUCCESS`, absent 0 with
  `ERROR_ENVVAR_NOT_FOUND`, other -> ERROR), `TOO_SMALL` when required >
  `buf_size`, capacity clamped to `UINT32_MAX` on the copy call, grown values
  (`got >= capacity`) returning `TOO_SMALL` only when `(size_t)got > buf_size`
  else `ERROR`, and success `*out_len` excluding NUL. Remove dead/duplicate
  `else` branches in the present-empty paths: since `buf_size > 0` is validated
  first, `needed == 1`, legacy `needed == 0` with `ERROR_SUCCESS`, and
  `got == 0` with `ERROR_SUCCESS` directly write `out_buf[0] = '\0'`,
  `*out_len = 0`, return `FOUND` without an unreachable `else TOO_SMALL`.
  Verify the unit compiles in the Windows config build.
- [x] 3.2 Update `tests/config/test_env_fallback_windows-amd64.c` with relative
  `#include "../../src/config/configPlatformEnv.h"` for the new contract, and
  replace the stale header comment (lines 12-15) that described the Windows
  "not found" vs Linux truncation deviation with the new unified sizing
  contract (no truncation deviation; empty/absent/long values sized via
  `GetEnvironmentVariableA`). Add/update:
  `test_env_lookup_rejects_invalid_arguments` (NULL/empty name, NULL `out_buf`,
  zero `buf_size`, NULL `out_len` -> `FUN_PLATFORM_ENV_ERROR`, `*out_len = 0`
  when non-NULL), `test_env_fallback_long_value_2000` (real process variable,
  complete 2000-byte value `FOUND`), `test_env_fallback_too_small_reports_size`
  (small buffer with canary bytes unchanged, `TOO_SMALL`, `*out_len == 2001`),
  `test_env_fallback_exact_fit_succeeds` (buffer of required size returns full
  value), plus updated absent `NOT_FOUND` and empty value `FOUND` length 0,
  restoring the environment. Run `tests/config/build-windows-amd64.bat` and
  `tests/config/test.exe` on Windows and verify all existing, shared
  (including 2.7/2.8) and new Windows tests pass; record counts.

## 4. Linux Platform Lookup, Stream Parser, Tests, ASan and Leak Check

- [x] 4.1 Implement D8 in `arch/config/linux-amd64/env.c` with relative
  includes `../../../src/config/configPlatformEnv.h` and
  `../../../src/config/configEnvStream.h`: new signature/argument validation,
  `envp` vector scan with exact `TOO_SMALL` required size for arbitrary
  lengths, remove `ENV_FALLBACK_CAPACITY`/`read_environ_block()`/
  `lookup_in_env_buffer()`, implement non-static
  `fun_config_env_stream_lookup()` with the persistent byte-wise state machine
  and `4096`-byte local chunk buffer, stopping at the matched value NUL or EOF,
  counting exact required size past the caller buffer, mapping reader failures
  to `FUN_PLATFORM_ENV_ERROR`; production `/proc/self/environ` fallback opens
  via `SYS_open` mapping `fd < 0` to `FUN_PLATFORM_ENV_ERROR` (not
  `NOT_FOUND`, `*out_len = 0`) and closes via `SYS_close` on every exit, and
  passes a raw `SYS_read` reader callback. No libc calls. Verify the unit
  compiles (`gcc -c` with the test flags) and `nm -u`/source inspection shows
  no libc symbols such as `getenv`, `strlen`, `malloc`; verify the open-failure
  branch by code inspection (reader callback tests cover read failures).
- [x] 4.2 Rewrite `tests/config/test_env_fallback_linux-amd64.c` to include
  relative `configPlatformEnv.h` and `configEnvStream.h`; remove the mirrored
  `FALLBACK_CAPACITY` define/commentary and use a test-local layout constant
  for block construction. Add/update deterministic tests:
  - `test_env_lookup_rejects_invalid_arguments` (all D1 invalid cases with
    `*out_len = 0` when non-NULL);
  - existing >64 KiB child blocks: tail variable beyond 64 KiB found
    (`tail-ok`), name straddling 64 KiB found (`straddle-ok`), 200-byte cut
    value returned in full with length 200, cut tail variable found;
  - cut-value too-small call into a 16-byte buffer with canary bytes: expects
    `TOO_SMALL`, `*out_len == 201`, canary unchanged;
  - small block includes a 2000-byte variable returned in full via the real
    `/proc/self/environ` fallback;
  - stream-parser callback tests with a fake reader: exact 4096-byte chunk
    boundary cases `test_env_stream_chunk_boundary_name`,
    `test_env_stream_chunk_boundary_separator` (`=`),
    `test_env_stream_chunk_boundary_value`, and
    `test_env_stream_chunk_boundary_terminator` (split name, `=`, value and
    terminating NUL across chunk 1/2), `test_env_stream_partial_reads` (1-byte
    chunks), `test_env_stream_reader_error` (immediate `-1` and data-then-`-1`
    both return `FUN_PLATFORM_ENV_ERROR`, not `NOT_FOUND`),
    `test_env_stream_eof_in_value` (reader returns `TARGET=value-without-nul`
    with no terminating NUL then EOF -> `FUN_PLATFORM_ENV_FOUND` with complete
    value), `test_env_stream_single_char_name` (one-byte variable name such as
    `A` in `A=one\0` matches and returns `one`),
    `test_env_stream_invalid_arguments`. Report each in the parent with
    `fun_test_platform_report`. Run `tests/config/build-linux-amd64.sh` and
    `tests/config/test` in WSL and verify all tests pass.
- [x] 4.3 Run the Linux config suite under AddressSanitizer for out-of-bounds/
  memory safety in WSL:
  `cd tests/config && CFLAGS_EXTRA="-fsanitize=address"
  LDFLAGS_EXTRA="-fsanitize=address" ./build-linux-amd64.sh &&
  ASAN_OPTIONS=detect_leaks=0 ./test`. Expected: all tests pass (exit 0), no
  `AddressSanitizer` error reports; record counts. (Use a gcc container as in
  the previous config change if WSL lacks the ASan runtime.)
- [x] 4.4 Run the config suite leak check on the ASan-instrumented binary in
  WSL: `cd tests/config && ASAN_OPTIONS=detect_leaks=1 ./test`. Expected: all
  tests pass, process exits 0, and output contains no `LeakSanitizer`,
  `Direct leak`, or `Indirect leak` report; this verifies duplicate CLI
  override, env-cache insertion, CLI parser error cleanup (including entries
  inserted by the injected parser in task 2.8), second-allocation-failure
  buffer cleanup and destroy free every owned copy. If an unrelated
  pre-existing leak appears, investigate it, fix any config-owned leak, and
  document/isolate the external leak while keeping the new ownership tests
  leak-free; record the exact output.

## 5. Integration Verification and Hygiene

- [x] 5.1 Run the complete config suite on Windows
  (`tests/config/build-windows-amd64.bat` then `test.exe`) and in WSL Linux
  (`tests/config/build-linux-amd64.sh` then `tests/config/test`); verify every
  existing and new test passes and record both counts. Note that the retained
  "Known deviation ..." scenario names in the MODIFIED Cross-Platform
  Consistency requirement are historical labels; the tests above assert
  matching Windows/Linux behavior for those cases.
- [x] 5.2 Run `./check-format.sh` and `./check-build-scripts.sh` (Git Bash or
  WSL) and verify both are clean; run `openspec validate harden-config-cascade
  --strict` and verify it reports the change as valid; verify the post-archive
  Constraints note in `design.md` D9/Migration Plan and Workflow follow-up is
  present and exact (task 5.5).
- [x] 5.3 Run `run-tests-windows-amd64.bat` on Windows and
  `./run-tests-linux-amd64.sh` in WSL; verify all suites pass (or record any
  pre-existing failure compared with `main`).
- [x] 5.4 Per `AGENTS.md`, vendored the library into `../fundamental-cli`
  (consumer base commit `fe55df8`) and ran the consumer smoke gate. **Windows
  smoke PASS**: `smoke-test-windows-amd64.bat` against the re-vendored library
  reported 19 passed, 0 failed. **Linux smoke BLOCKED (pre-existing consumer
  failure, not this change)**: `./smoke-test-linux-amd64.sh` is blocked by
  OPEN consumer issue `nebojsa-simic/fundamental-cli#13` ("Linux build/smoke is
  broken: stale source list and hosted page-size under -nostdlib"; related
  open #10/#11). Reproduced at consumer base `fe55df8` extracted to a temp
  dir outside the workspace in WSL bash: `bash build-linux-amd64.sh` fails
  with undefined references `fun_signals_install_handlers`,
  `cmd_update_execute`, `fun_vendor_fundamental`, `sysconf`
  (`fileReadMmap.c`/`fileWriteMmap.c`), `fun_stream_from_file` and
  `fun_stream_read`; the consumer build script also masks the non-zero exit
  (no `set -e`/error check). Linux smoke was not fixed inside this change;
  vendored files will be committed/pushed to `../fundamental-cli` in its own
  commit per `AGENTS.md`. Do not claim Linux smoke passed.
- [x] 5.5 Confirm the stale baseline Constraints line ("Load operation always
  succeeds unless app_name is NULL or memory allocation fails") is recorded as
  a post-archive edit (not delta-modifiable) with the exact replacement wording
  and target `openspec/specs/config/spec.md` in `design.md` D9 (referenced by
  Migration Plan) and the Workflow follow-up, and is verified by task 5.2
  before archiving. Verify by reading those sections.

## Workflow follow-up

- Archive the change with `openspec archive harden-config-cascade` after review
  and verification are green (the CLI syncs the config spec delta).
- After archive sync, apply the recorded baseline Constraints edit in
  `openspec/specs/config/spec.md`, replacing "Load operation always succeeds
  unless app_name is NULL or memory allocation fails" with "Load succeeds
  unless the app name is invalid, a source fails (INI read, env identity lookup,
  CLI parse), or memory allocation fails."; rerun `openspec validate --specs`
  and confirm it passes.
- Commit and push the re-vendored files to `../fundamental-cli` in its own
  commit per `AGENTS.md` (consumer base `fe55df8`); Windows smoke passed
  (19/0), while Linux smoke remains blocked by OPEN consumer issue #13
  (`nebojsa-simic/fundamental-cli#13`, stale source list and hosted page-size
  under `-nostdlib`, related #10/#11), not fixed by this change.
- Close GitHub issue #13 (config env/CLI value-pool fallback) once the change
  is pushed. (This is the Fundamental library issue, distinct from the
  consumer repo's `fundamental-cli#13`.)
