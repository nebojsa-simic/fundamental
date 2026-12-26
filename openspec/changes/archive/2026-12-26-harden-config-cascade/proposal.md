# Proposal

## Why

The config cascade silently loses values when fixed limits are reached: an
8 KiB CLI pool drops later `--config:` arguments after `fun_hashmap_put()`
fails, an 8 KiB environment pool stops caching lookups so a present higher
priority value falls through to INI, a 1024-byte lookup buffer truncates long
values (or reports them as not found on Windows), and the Linux
`/proc/self/environ` fallback truncates or misses values beyond 64 KiB. These
paths violate the CLI > environment > INI priority promise and produce
different results on Windows and Linux (GitHub issue #13).

## What Changes

- Remove the fixed CLI and environment pools. CLI and environment entries are
  stored as per-entry exact-size heap copies owned by the `Config` and freed by
  `fun_config_destroy()`. A later CLI argument for the same key frees the value
  it replaces. The public `CONFIG_CLI_POOL_SIZE` / `CONFIG_ENV_POOL_SIZE`
  macros and pool fields are removed (**BREAKING** for any source that
  references them or relies on the struct layout; `Config` remains opaque and
  API callers only need to recompile).
- Check CLI allocation and hash-map insertion failures in the CLI parser and
  propagate them out of `fun_config_init()` instead of ignoring them.
- Replace the internal single-buffer platform environment lookup with a
  contract that reports found, not found, buffer-too-small (with the exact
  required size including NUL), or platform error. The cascade retries with an
  allocated buffer sized from the reported requirement, bounded against an
  environment that keeps changing, caches owned key/value copies, and surfaces
  lookup/allocation/map failures as errors instead of falling through to INI.
- Add clean internal callback seams under `src/config/` used by production
  code and deterministic tests: a callback-driven sized/retry env lookup
  helper (with a matching allocator callback for transformed-name
  construction), an init-ops hook for injected identity lookup/CLI parser
  failures, and a Linux stream-parser function taking a reader callback. No
  production code depends on a test-only `#ifdef`.
- Add `ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED` (226) for platform environment
  lookup failures and update the `ERROR_RESULT_CONFIG_INVALID_APP_NAME` message
  to cover overlong names as well as empty ones.
- Windows queries the required size with `GetEnvironmentVariableA(name, NULL,
  0)` and distinguishes empty, absent, too-small, and error results.
- Linux scans the startup `envp` vector without a length limit and streams
  `/proc/self/environ` to the end of the matched entry or EOF in fixed-size
  chunks with raw syscalls only, matching entries across chunk boundaries with
  no 64 KiB cap and no truncation. Open/read failures are reported as platform
  errors.
- Getters (`get_string`, `get_int`, `get_bool`), `fun_config_has()` and the
  `*_or_default()` wrappers propagate non-not-found errors; defaults apply
  only when the key is absent, and a lookup failure never falls through to INI.
- Reject application names whose length is at least `CONFIG_APP_NAME_MAX` with
  `ERROR_CODE_CONFIG_INVALID_APP_NAME` consistently from explicit, environment
  and argv identity sources. Build transformed environment variable names at
  full length instead of truncating them to the old 512-byte stack buffer. A
  single portable rule treats the INI source as absent (skipped, path not
  captured) when the accepted app name's `{app_name}.ini` component exceeds
  255 bytes or the raw full INI path length reaches 260 bytes, computed from
  `exe_dir` plus a separator unless `exe_dir` ends in `/` or `\` plus
  `{app_name}.ini` before `Path` rendering/normalization; the environment
  prefix still uses the full name and `fun_config_set_ini()` reports
  `ERROR_CODE_CONFIG_INI_NOT_FOUND`.
- Update the public header and `.opencode/skills/fundamental-config.md`
  documentation, replace the old truncation/deviation requirements in the
  config spec, and add deterministic regression coverage on Windows and Linux
  (including AddressSanitizer memory-safety and leak checks for the config
  suite and fallback parser).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `config`: lossless CLI and environment storage, sized environment lookup
  with error propagation, full-block Linux environment fallback, application
  identity and transformed environment-name bounds, deterministic
  initialization failure propagation, and removal of the old platform
  deviation and fallback truncation requirements.

## Impact

- `include/fundamental/config/config.h` (pool macros/fields removed, docs and
  error lists updated) and `include/fundamental/error/error.h` (code 226, its
  `ERROR_RESULT_*` static, and the overlong `INVALID_APP_NAME` message).
- `src/config/config.c`, `src/config/cliParser.c`, new internal headers under
  `src/config/` (`configPlatformEnv.h`, `configEnvLookup.h`,
  `configEnvStream.h`, `configInternal.h`, `cliParser.h`), and
  `arch/config/{linux,windows}-amd64/env.c`.
- `tests/config/` shared tests and both platform fallback units, including
  manual large mock-environment storage, pool-pressure/long-value regressions,
  internal seam unit tests, Linux stream-parser boundary/failure tests, and
  ASan memory-safety plus leak-detection runs.
- `.opencode/skills/fundamental-config.md` documentation for the new bounds
  and error behavior.
- No new C source files and no build-script changes: the new files are headers
  included by existing translation units with relative paths, so the existing
  `-Iinclude`-only build scripts keep working. There are no new dependencies
  and no behavior changes outside the config module and its error code/docs.
