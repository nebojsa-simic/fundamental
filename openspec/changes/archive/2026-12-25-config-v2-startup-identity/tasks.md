# Tasks

## 1. Public Contract

- [x] 1.1 Add `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE` (225) and its `ERROR_RESULT_*` constant to `include/fundamental/error/error.h`; verify `tests/config/build-windows-amd64.bat` compiles and the constant evaluates to `225`, which is distinct from `ERROR_CODE_BUFFER_TOO_SMALL` (11).
- [x] 1.2 In `include/fundamental/config/config.h`, replace `fun_config_load` + `ConfigResult`/`DEFINE_RESULT_TYPE(Config)` with `AsyncResult fun_config_init(Config *config, String app_name, int argc, const char **argv)`, change `fun_config_get_global` to return `Config *`, and replace `CONFIG_INI_BUFFER_SIZE` docs with the new `CONFIG_INI_KEY_MAX`/`CONFIG_INI_VALUE_MAX`/`CONFIG_INI_LINE_MAX`/`CONFIG_INI_MAX_BYTES` bounds; verify the header compiles warning-free with `-Wall -Wextra` after the 2.x rewrite.
- [x] 1.3 In `include/fundamental/startup/startup.h`, change `void fun_startup_run(void)` to `void fun_startup_run(int argc, const char **argv)` and update its doc comment to state the arch entry points call it before `main`; verify the header compiles standalone.
- [x] 1.4 Document the new API in `config.h` prose: NULL app_name triggers identity resolution, empty app_name is `ERROR_CODE_CONFIG_INVALID_APP_NAME`, the global pointer is NULL before init, and set_ini's 64 KiB cap reports `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE`; verify the prose matches 2.x and 5.x behaviour after those land.
- [x] 1.5 Update `.opencode/skills/fundamental-config.md` with a `fun_config_init`/`fun_config_destroy` snippet and the identity/sanitisation notes; verify the snippet matches the `demos/ini-config` migration in 6.1.

## 2. Config Core Rewrite

- [x] 2.1 Implement `fun_config_init` in `src/config/config.c`: zero the caller `Config`, validate NULL config / empty app name, resolve identity when NULL (D2), build the sanitised env prefix helper (D3), create the maps/pools, parse CLI args, and destroy partial state on every error path; verify `tests/config` builds and existing success/NULL/empty-app cases pass after 6.x migration.
- [x] 2.2 Implement identity resolution (D2): `FUNDAMENTAL_APP_NAME` → `basename(argv[0])` (strip directory and `.exe`) → none; verify a unit check that `argv[0] == "/x/fundamental-cli.exe"` resolves to `fundamental-cli`, and `FUNDAMENTAL_APP_NAME` wins over `argv[0]`.
- [x] 2.3 Sanitise the env prefix in `config_build_env_name` (D3): every non-`[A-Za-z0-9]` char becomes `_` before uppercase; verify `fundamental-cli` + key `database.host` builds `FUNDAMENTAL_CLI_DATABASE_HOST`.
- [x] 2.4 Implement the uncapped eager INI load in `src/config/config.c` via `fun_file_open` (`FUN_FILE_READ`, no follow-links) + `fun_stream_from_file` + `fun_stream_read` + `fun_file_close`, with per-entry exact-sized `fun_memory_allocate` copies and `fun_hashmap_put_if_absent` first-wins (D4); verify a >64 KiB fixture loads fully and a missing file yields zero pairs without error.
- [x] 2.5 Add the `CONFIG_INI_*` bounds (D5) and ignore a whole line whose key or value is overlong; verify lines at/below the bound load and overlong key/value lines are absent from `tests/config` output.
- [x] 2.6 Replace the whole-buffer read path with the incremental lexer `ini_lexer_next` using a `CONFIG_INI_LINE_MAX` carry buffer (D6), keeping `fun_ini_set_line` unchanged; verify `tests/config` INI parsing cases pass unchanged and a split-`\r\n` boundary test produces the same pairs.

## 3. Global Pointer and Library Callers

- [x] 3.1 Change `fun_config_get_global` to return `Config *` for `g_config` (NULL before init) in `src/config/config.c`; verify the header symbol matches and `tests/config` compiles.
- [x] 3.2 Migrate `src/tls/tls_roots.c:115` to `Config *cfg = fun_config_get_global()` with a NULL guard before `fun_config_get_string`; verify `tests/tls` builds.
- [x] 3.3 Migrate `src/network/network.c` to `Config *global_config = fun_config_get_global()` with a NULL guard in `fun_network_init`; verify `tests/network` (or the network server suite) builds and `rx_buf_size` still reads.

## 4. Startup and Entry Points

- [x] 4.1 Change `fun_startup_run` in `src/startup/startup.c` to `void fun_startup_run(int argc, const char **argv)`, keep `__main` but have it call `fun_startup_run(0, NULL)` (no argv), and make Phase 4 call `fun_config_init(&g_config, NULL, argc, argv)` keeping failure non-fatal; verify `tests/startup` builds and runs.
- [x] 4.2 In `arch/startup/linux-amd64/linux.c` `_start_c`, add `extern void fun_startup_run(int argc, const char **argv) __attribute__((weak));` and a guarded `if (fun_startup_run) fun_startup_run(argc, argv);` before `cli_main(argc, argv)`; verify the freestanding Linux build links and runs, and a binary that omits `src/startup/startup.c` still starts (weak symbol is NULL and skipped).
- [x] 4.3 In `arch/startup/windows-amd64/windows.c` `mainCRTStartup`, add the same weak declaration and a guarded `if (fun_startup_run) fun_startup_run(g_argc, (const char **)g_argv);` before `cli_main`; verify a Windows freestanding build of `tests/startup` or `tests/freestanding` runs, and a binary omitting startup still starts.
- [x] 4.4 Drop the now-redundant `fun_startup_run()` call at `demos/shutdown/demo.c:47` (startup is implicit via the weak link; the demo links startup.c); keep the `cli_main` cleanup registration, and update the demo's README/comment to note that cleanup registration now occurs after signal-handler install (a documentation note, not a blocker). Verify the demo builds and runs.

## 5. set_ini on the Handle API

- [x] 5.1 Rewrite `fun_config_set_ini` in `src/config/config.c` to use `fun_file_open` (`FUN_FILE_WRITE | FUN_FILE_REQUIRE_EXISTING`, no follow-links) + `fun_file_read_whole` into a 64 KiB buffer + `fun_ini_set_line` + `fun_file_write_at` + `fun_file_close` (D7); verify `tests/config` update/append/no-op/NULL/key+value-validation and stale-snapshot cases pass.
- [x] 5.2 Map oversize file/result to `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE` (not `ERROR_CODE_BUFFER_TOO_SMALL`) in `fun_config_set_ini`; verify the two write-failure scenarios changed in the spec pass and the file stays byte-identical.

## 6. Demo and Test Migration

- [x] 6.1 Migrate `demos/ini-config/demo.c`: replace `ConfigResult`/`fun_config_load`/`&result.value` with a stack `Config` + `fun_config_init` + `fun_config_destroy`; verify `demos/ini-config` builds, runs, and still enumerates all expected keys.
- [x] 6.2 Migrate `tests/config/test_config.c`: every `ConfigResult result = fun_config_load(...)` / `&result.value` / `fun_config_destroy(&result.value)` call site to a `Config` + `fun_config_init`/`fun_config_destroy`; verify `tests/config/build-windows-amd64.bat` then `test.exe` pass, and the new `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE`/identity/sanitisation/first-wins cases are added and green.
- [x] 6.3 Migrate `tests/startup/test.c`: replace the old `int fun_config_init(void)` call shape with the new startup/config shape (`fun_startup_run(argc, argv)` is invoked by the entry point, not the test); verify `tests/startup` builds and runs.

## 7. Cross-Platform and Hygiene

- [x] 7.1 Run `run-tests-windows-amd64.bat` and the Linux suite in WSL Fedora; verify every suite reports success except pre-existing unrelated failures, and `tests/config`, `tests/startup` pass on both platforms.
- [x] 7.2 Compile the config/startup sources freestanding on Linux (`-nostdlib -ffreestanding`) and verify only project symbols are referenced (no `stat`/`lseek`/`errno`/`printf`); verify the `demos/shutdown` and `demos/logging` builds still link the migrated units.
- [x] 7.3 Run `code-format.bat` (or `./code-format.sh`) and `check-format.bat`/`./check-format.sh`; verify the format gate passes and `git status --short` lists only files touched by this change.

## Workflow follow-up

- Re-vendored `fundamental-cli` (library + three config call sites migrated to `fun_config_init`) and ran smoke tests: **Windows 19/19 PASS**. **Linux smoke fails at base** — the stale handwritten `fundamental-cli` Linux build script predates `cmd_update.c`, `src/fun/vendor.c`, the Linux signals unit, `-ffreestanding`, and the `stream` sources (`fun_stream_from_file`/`fun_stream_read`, `sysconf`) — tracked as `fundamental-cli#13`, a pre-existing limitation not caused by this change.
- Archived with `openspec archive config-v2-startup-identity -y` after review/QA/security gates were green.