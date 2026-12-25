# Proposal

## Why

The config module today loads configuration through a synchronous, whole-buffer
path that caps the INI file at 64 KiB, hard-codes the application name as
`"fundamental"` during startup, and can be called before the process knows its
own identity or arguments. This is Slice 5 of issue #18: make the `Config`
caller-owned and async-initialised over the already-landed `FunStream`/`FileHandle`
APIs, give startup the process `argc`/`argv`, and resolve what "this application"
actually is so the right INI file and environment prefix are used.

## What Changes

- Replace `ConfigResult fun_config_load(String, int, const char **)` with an
  async entrypoint `AsyncResult fun_config_init(Config *config, String app_name,
  int argc, const char **argv)` that initialises a caller-owned `Config`.
  **BREAKING** — every config caller changes, and the `ConfigResult` type
  (`DEFINE_RESULT_TYPE(Config)`) is removed.
- Remove `fun_config_load` and the old `int fun_config_init(void)`.
  **BREAKING**.
- `fun_config_get_global()` now returns `Config *` (NULL before init) instead of
  a by-value copy. **BREAKING** for the two library callers that copied it.
- Load the INI file eagerly and uncapped: `fun_file_open` (read, no
  follow-links) + `fun_stream_from_file` + `fun_stream_read` + `fun_file_close`,
  with no `stat`, no `lseek` probe and no `bytes_read != file_size` check. A
  missing INI is not an error and yields zero INI pairs.
- Parse incrementally with an `ini_lexer_next()` carry-buffer lexer that produces
  byte-boundary-identical results (including a `\r\n` split across chunks);
  bound entries by `CONFIG_INI_KEY_MAX` (256), `CONFIG_INI_VALUE_MAX` (2048),
  `CONFIG_INI_LINE_MAX` and `CONFIG_INI_MAX_BYTES` (2 MiB). Overlong key/value
  ignores the whole line.
- Duplicate INI keys now keep the **first** value silently (via
  `fun_hashmap_put_if_absent`), where the whole-buffer parser was last-wins.
  `fun_config_set_ini` deliberately retains its last-occurrence rewrite, so a
  value written to a duplicated key may not read back until the earlier duplicate
  is removed — an asymmetry reconciled by the deferred streaming/atomic writer
  (Slice 6).
- Resolve application identity inside `fun_config_init` when `app_name` is NULL:
  `FUNDAMENTAL_APP_NAME` environment variable, else `basename(argv[0])` with
  directory and `.exe` stripped, else no identity (CLI `--config:` only).
  Empty `app_name` is `ERROR_CODE_CONFIG_INVALID_APP_NAME`.
- Sanitise the environment-variable prefix: every non-`[A-Za-z0-9]` character of
  the app name becomes `_` (`fundamental-cli` → `FUNDAMENTAL_CLI_`).
- `fun_config_set_ini` moves to the file-handle API and keeps a 64 KiB rewrite
  cap reported through a new dedicated error code
  `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE` (distinct from
  `ERROR_CODE_BUFFER_TOO_SMALL`), because the streaming/atomic writer is
  deferred. All other set semantics (byte preservation, last-occurrence rewrite,
  link/non-regular/missing refusal, no fsync, partial-write caveat) are kept.
- `fun_startup_run(int argc, const char **argv)` replaces
  `fun_startup_run(void)` and is called by the arch entry points
  (`_start_c` / `mainCRTStartup`), which already hold argv, through a weak
  reference that is skipped when `src/startup/startup.c` is not linked.
  **BREAKING**. `__main()` is kept and calls `fun_startup_run(0, NULL)` for hosted
  auto-startup. Phase 4 calls `fun_config_init(&g_config, NULL, argc, argv)`;
  config failure stays non-fatal.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `config`: rewrites the load/init requirement blocks (caller-owned async init,
  application identity resolution, uncapped eager INI loading, entry bounds,
  incremental lexer parity, duplicate-key first-wins, the
  `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE` cap error, and the removal of
  `fun_config_load`).
- `startup-framework`: `fun_startup_run` takes `argc`/`argv` and is invoked by
  the entry points; Phase 4 initialises the global config through the resolved
  identity (config failure remains non-fatal).

## Impact

- `include/fundamental/config/config.h` — new `fun_config_init` / pointer-returning
  `fun_config_get_global`; remove `fun_config_load` and `ConfigResult`; move INI
  caps to `CONFIG_INI_*` bounds; document the resolved/app-name and cap-error
  contracts.
- `include/fundamental/error/error.h` — new `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE`
  and its `ERROR_RESULT_*` constant.
- `include/fundamental/startup/startup.h` — `fun_startup_run(int, const char **)`.
- `src/config/config.c` — rewrite load into `fun_config_init` (identity,
  eager streamed INI load, first-wins, per-entry allocations); global becomes a
  pointer accessor; `fun_config_set_ini` moves to the file-handle API with the
  new cap-error code.
- `src/config/iniParser.c` — replace the whole-buffer read path with the
  incremental lexer; retain `fun_ini_set_line` unchanged.
- `src/startup/startup.c` — new signature, keep `__main` calling
  `fun_startup_run(0, NULL)`, wire `argc`/`argv`, call
  `fun_config_init(&g_config, NULL, argc, argv)`.
- `arch/startup/{windows-amd64,linux-amd64}` — declare `fun_startup_run` weak and
  call it (guarded) with `argc`/`argv` before `cli_main`.
- `src/tls/tls_roots.c`, `src/network/network.c` — pointer-based global access
  with NULL guard.
- `demos/ini-config/demo.c`, `tests/config/test_config.c`,
  `tests/startup/test.c` — migrate to `Config` + `fun_config_init`/`destroy`.
- No change to `file`/`stream` modules (already landed in slices 4a/4b).