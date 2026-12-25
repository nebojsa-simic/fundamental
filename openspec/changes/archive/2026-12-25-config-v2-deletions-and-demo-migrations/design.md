# Design

## Context

See proposal.md - Why. The tree currently has two competing whole-file read
paths: the three hand-rolled `fun_platform_*` helpers in `arch/config/*/env.c`
(kept only for the config write path and the Linux env fallback) and the
caller-owned `FileHandle` API (`fun_file_open` / `fun_file_size_of` /
`fun_file_read_whole` / `fun_file_close`). `config-v2-startup-identity` moved
`src/config/*` off the helpers, so the helpers are now reachable only from the
Linux `/proc/self/environ` fallback. The four remaining whole-buffer callers
(`tls_roots.c` and three demos) do `fun_file_size` (path-based stat) then
`fun_memory_allocate(size)` then `fun_read_file_in_memory`, a pattern that is
path-based and TOCTOU-prone relative to the handle API.

## Goals / Non-Goals

**Goals:**

- Delete the three `fun_platform_*` helpers on both platforms and their tests,
  leaving `arch/config/*/env.c` with only the four retained functions.
- Rewrite the Linux `/proc/self/environ` fallback with raw syscalls, preserving
  its 64 KiB capacity and terminator-inside-buffer invariant.
- Move the four remaining whole-buffer callers onto the handle API with no
  observable behaviour change (same caps, same NUL-termination, same failure
  outcomes).

**Non-Goals:**

- Do not delete `fun_file_size` (filesystem), `fun_read_file_in_memory`, the
  one-shot structs, or any `arch/file` strategy unit.
- Do not touch `gguf`'s private mmap, or `gpt-demo/tools/inspect_gguf.c`
  (which uses `fun_read_file_in_memory` without the `fun_file_size` dance).
- Do not change file/stream module behaviour; Slice 6/7 stay deferred.

## Decisions

### 1. Deletion scope in `arch/config/*/env.c`

Remove `fun_platform_read_text_file`, `fun_platform_get_file_size` and
`fun_platform_write_text_file` entirely. On Windows this also removes the
static `fun_platform_is_reparse_point` helper, which only those three
functions used. The retained surface is exactly
`fun_arch_get_envp` / `fun_arch_set_envp`, `fun_platform_env_lookup` and
`fun_platform_get_executable_dir`.

- Alternative: keep a private static copy of the read helper for the Linux env
  fallback. Rejected: it re-introduces the deleted logic under a new name and
  defeats the purpose of the deletion.

### 2. Linux `/proc/self/environ` fallback rewrite

`read_environ_block()` currently calls `fun_platform_read_text_file(...)`. It
becomes a direct raw-syscall read: `SYS_open("/proc/self/environ", O_RDONLY)`,
a `SYS_read` loop up to `capacity - 1` bytes, `SYS_close`, then
`buffer[bytes_read] = '\0'` and `*out_len = bytes_read`. The
`ENV_FALLBACK_CAPACITY` (65536) and `env_buf[ENV_FALLBACK_CAPACITY + 1]` layout
are unchanged, so the terminator stays inside the buffer and the 64 KiB cap is
preserved. The open/read/close syscall numbers, the syscall helper inlines and
`O_RDONLY` are already present in the unit; no libc is introduced. The
now-unused stat machinery that only the deleted helpers referenced
(`fd_is_regular_file`, `struct linux_stat`, the `S_*` mode bits, and the
`SYS_fstat`/`SYS_lseek`/`SYS_write`/`O_WRONLY`/`O_TRUNC`/`O_NONBLOCK`/
`O_NOFOLLOW`/`SEEK_END` defines) is removed as dead code.

- Alternative: keep the `O_NOFOLLOW`/`O_NONBLOCK` flags and the
  `fd_is_regular_file` check the old helper used. Rejected: the path is a
  fixed, kernel-provided procfs node (its final component `environ` is not a
  symlink), so the no-follow and regular-file guards add no protection here and
  would keep the dead stat machinery alive.

### 3. Handle-API migration pattern

Each migrated caller replaces the `fun_file_size`+allocate+`fun_read_file_in_memory`
block with:

- `fun_file_open(&h, path, FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS, FILE_MODE_AUTO)`
- `fun_file_size_of(&h, &size)`
- allocate: `size + 1` for the two NUL-terminating callers (`tls_roots`,
  `pem-inspect`), exact `size` for the two binary callers (`untar`,
  `gzip-decompress`), both after rejecting `size == 0`
- `fun_file_read_whole(&h, mem, &total)`
- `fun_file_close(&h)`

Each step is awaited with `fun_async_await_result(..., -1)`, matching the
already-landed handle API. The handle replaces the `Path` + `fun_path_from_cstr`
validation: the open reports a bad path directly, and the size comes from the
same open handle (`fstat`/`GetFileSizeEx`), removing the path-based stat race.
Per-caller behaviour preserved:

- `tls_roots.c`: keep `TLS_PEM_MAX_FILE` cap and the `size == 0` reject;
  allocate `size + 1` and NUL-terminate at `[size]` (`*out_size = size`).
- `pem-inspect/demo.c`: keep `DEMO_MAX_FILE` cap, the empty-file reject, and
  the `size + 1` allocation with `bytes[size] = '\0'`.
- `untar/demo.c` and `gzip-decompress/demo.c`: binary consumers — allocate
  exactly `size` (reject `size == 0`), no NUL-terminator; the reported byte
  count for downstream decoders comes from the size queried on the handle
  (equal to `total` in the steady state).

- Alternative: read via `fun_file_read_at` in a loop to avoid a size probe.
  Rejected: the callers already need the size to size their buffers, and
  `fun_file_size_of` + `fun_file_read_whole` is the intended exact-read path on
  one handle.

### 4. Path-object and include cleanup

For `untar` and `gzip-decompress`, the `path_for()` helper, `path_buffer`,
`components` and `Path` locals exist only to feed `fun_file_size`; they are
removed, and the `fundamental/filesystem/path.h` / `.../filesystem.h` includes
are dropped where nothing else uses them. For `pem-inspect`, the same locals
inside `read_whole_file()` are removed. The `fun_file_open` path argument is the
raw `arg` string, so no path object is needed.

### 5. Tests and build scripts

Delete `tests/config/test_file_access_windows-amd64.c` and
`tests/config/test_file_access_linux-amd64.c` and remove them from
`tests/config/build-windows-amd64.bat` and `build-linux-amd64.sh`.
`test_env_fallback_linux-amd64.c` keeps testing `fun_platform_env_lookup`
directly; only its header comment that names the deleted helper is refreshed.

## Risks / Trade-offs

- [Dropping `fun_path_from_cstr` validation changes a demo's first failure
  message] → mitigated: the demo prints the same generic "cannot read/open"
  error, and the path argument is validated by the open itself.
- [A file grown by another process between `size_of` and `read_whole` would hit
  `BUFFER_TOO_SMALL`] → the size is queried on the already-open handle, so the
  size/read use one descriptor with no path re-resolution; concurrent appends
  were out of scope before this change too.
- [Linux procfs short-read semantics] → the read loop with the existing
  `capacity - 1` bound caps the transfer at 64 KiB and NUL-terminates exactly as
  the old helper did.

## Migration Plan

1. Land the `arch/config/*/env.c` deletion + Linux fallback rewrite and the
   test removals, and verify `tests/config` is green on both platforms.
2. Migrate `tls_roots.c` and the three demos, verifying `tests/tls`,
   `demos/untar`, `demos/gzip-decompress` and `demos/pem-inspect` build and run.
3. Re-vendor `fundamental-cli` and run its smoke tests.

No rollback beyond normal `git revert`: the change removes internal helpers
that no caller references, so the diff is self-contained.