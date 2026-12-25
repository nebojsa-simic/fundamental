# Tasks

## 1. Delete the platform file helpers

- [x] 1.1 In `arch/config/windows-amd64/env.c`, remove `fun_platform_read_text_file`, `fun_platform_get_file_size`, `fun_platform_write_text_file`, the static `fun_platform_is_reparse_point` and their doc comments, keeping only `fun_arch_get_envp`/`fun_arch_set_envp`, `fun_platform_env_lookup` and `fun_platform_get_executable_dir`; also trim the removed functions from the file-header `Provides:` block; verify `grep` shows no lingering references and `tests\config\build-windows-amd64.bat` succeeds.
- [x] 1.2 In `arch/config/linux-amd64/env.c`, remove the same three functions, the forward declaration of `fun_platform_read_text_file` (`/* Forward declaration */` block), and the now-unused stat machinery they alone referenced (`fd_is_regular_file`, `struct linux_stat`, the `S_*`/`O_WRONLY`/`O_TRUNC`/`O_NONBLOCK`/`O_NOFOLLOW`/`SEEK_END` defines, `SYS_fstat`/`SYS_lseek`/`SYS_write`); verify `grep` shows no lingering references and `tests/config/build-linux-amd64.sh` succeeds.
- [x] 1.3 Rewrite `read_environ_block()` in `arch/config/linux-amd64/env.c` to read `/proc/self/environ` directly with `SYS_open(O_RDONLY)` + a `SYS_read` loop bounded by `capacity - 1` + `SYS_close`, NUL-terminating at `buffer[bytes_read]`; update the three comments that name `fun_platform_read_text_file()` (the `ENV_FALLBACK_CAPACITY` comment, the `read_environ_block` doc comment and the `env_buf` comment in `fun_platform_env_lookup`); verify the Linux env-fallback regression test (`--child-big`, `--child-cut`, `--child-small`) passes and the unit still uses no libc (`open`/`read`/`close`/`errno` appear nowhere; only the syscall wrappers).

## 2. Remove the helper-specific tests and their wiring

- [x] 2.1 Delete `tests/config/test_file_access_windows-amd64.c` and `tests/config/test_file_access_linux-amd64.c`, and drop them from `tests/config/build-windows-amd64.bat` and `tests/config/build-linux-amd64.sh`; verify both build scripts succeed and the config test binary (`test.exe` / `test`) is produced and runs green.
- [x] 2.2 Remove the `fun_test_file_access_run(&passed, &failed);` call from `tests/config/test_config.c` (around line 2750) and the `fun_test_file_access_run` declaration block (including its doc comment) from `tests/config/platform_tests.h`; verify the config suite builds cleanly on both platforms with no undefined-reference error and still runs green.
- [x] 2.3 Refresh the stale header comment in `tests/config/test_env_fallback_linux-amd64.c` that names `fun_platform_read_text_file()`; verify the file still compiles and its env-fallback checks still pass under the Linux build.

## 3. Migrate TLS root loading

- [x] 3.1 In `src/tls/tls_roots.c`, rewrite `read_whole_file()` to use `fun_file_open(&h, path, FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS, FILE_MODE_AUTO)` + `fun_file_size_of` + `fun_memory_allocate(size + 1)` + `fun_file_read_whole` + `fun_file_close`, awaited via `fun_async_await_result(..., -1)`, keeping the `TLS_PEM_MAX_FILE` cap, the `size == 0` reject and the NUL-termination at `[size]`; verify by compiling the unit standalone (`gcc -c -I include -Wall -Wextra src/tls/tls_roots.c`) with no errors, since no in-tree build links it — the `fundamental-cli` re-vendor smoke (task 6.2) provides the remaining link coverage via its recursive source scan.

## 4. Migrate the demos

- [x] 4.1 In `demos/untar/demo.c`, replace the `fun_path_from_cstr`/`fun_file_size`/`fun_read_file_in_memory` block with the handle API (`fun_file_open` with `FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS` and `FILE_MODE_AUTO`, `fun_file_size_of` rejecting `size == 0`, allocate `size`, `fun_file_read_whole`, `fun_file_close`) and remove the now-unused `path_for`/`Path` locals and path/filesystem includes; verify `demos/untar` builds and runs against a real `.tar` on both platforms where a build script exists.
- [x] 4.2 In `demos/gzip-decompress/demo.c`, apply the same handle-API migration as 4.1 (allocate `size`, reject `size == 0`, no NUL-terminator) and drop the unused path machinery; verify the demo builds and round-trips a `.tar.gz` to a matching `.tar` on both platforms.
- [x] 4.3 In `demos/pem-inspect/demo.c`, rewrite `read_whole_file()` to the handle API, keeping the `DEMO_MAX_FILE` cap, the empty-file reject and the `size + 1` allocation with `bytes[size] = '\0'`, and drop the unused `Path` locals/includes inside the function; verify the demo builds and inspects `sample.pem` on both platforms, still printing `Done.` and exiting 0, and rejects an empty and an oversized file as before.
- [x] 4.4 Remove the now-unused filesystem sources from the three demos' build scripts (`src/filesystem/file_size.c` and `src/filesystem/path.c` plus the matching `arch/filesystem/<platform>/file_size.c`/`path.c` entries they were added for) and update each script's header `Dependencies:` comment; keep any source the demo still needs (e.g. untar's `src/archive/extract.c` still uses `directory.c`/`file_create.c`), removing only entries that are provably unused, and verify each demo still builds and runs on the platform(s) its scripts target after the removal.

## 5. Hygiene gates

- [x] 5.1 Run `check-format.bat` (or `./check-format.sh`) and fix any formatting drift in the touched `.c`/`.h` files; verify it prints `Format check passed` and exits 0.
- [x] 5.2 Run `./check-build-scripts.sh` and verify it passes (no build script ends on a command that can mask a failed compile).

## 6. Integration and vendoring

- [x] 6.1 Run `run-tests-windows-amd64.bat` and `./run-tests-linux-amd64.sh`; verify both end green apart from pre-existing skips (especially `tests/config`, `tests/tls`, `tests/fileHandle`).
- [x] 6.2 Re-vendor `fundamental` into `../fundamental-cli/vendor/fundamental/` (`./vendor-fundamental.sh`) and run the `fundamental-cli` smoke test. Result: Windows smoke **19/19 PASS**; Linux smoke remains broken only at its existing base issue (`fundamental-cli#13`: stale handwritten Linux build script predating `cmd_update.c`/`src/fun/vendor.c`/the signals unit/`-ffreestanding`/the `stream` sources), with no regression caused by the vendored deletion (the deleted helpers were never referenced by `fundamental-cli`'s own source).

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result with `openspec validate --all`.