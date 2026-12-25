# Proposal

## Why

The prior change (`config-v2-startup-identity`) moved config off the
hand-rolled platform file helpers, but the helpers themselves and their
dedicated test units remain in the tree, and four call sites still use the
TOCTOU-prone `fun_file_size` + allocate + `fun_read_file_in_memory` whole-buffer
dance. This change deletes the dead helpers and migrates those callers onto the
caller-owned `FileHandle` API that already landed, so the tree no longer
carries two competing whole-file read paths.

## What Changes

- Remove `fun_platform_read_text_file`, `fun_platform_get_file_size` and
  `fun_platform_write_text_file` from both `arch/config/linux-amd64/env.c` and
  `arch/config/windows-amd64/env.c`, keeping only `fun_arch_get_envp`,
  `fun_arch_set_envp`, `fun_platform_env_lookup` and
  `fun_platform_get_executable_dir`.
- Rewrite the Linux `fun_platform_env_lookup` `/proc/self/environ` fallback to
  read directly with the unit's raw `SYS_open`/`SYS_read`/`SYS_close` syscalls
  (no libc), preserving the 64 KiB fallback capacity and NUL-terminator
  behaviour; the O_NOFOLLOW/O_NONBLOCK flags and `fd_is_regular_file` guard are
  dropped, because the trailing component is a fixed kernel procfs node that is
  never a symlink.
- Delete `tests/config/test_file_access_windows-amd64.c` and
  `tests/config/test_file_access_linux-amd64.c` and drop them from the config
  build scripts.
- Migrate `src/tls/tls_roots.c` and the `untar`, `gzip-decompress` and
  `pem-inspect` demos from `fun_file_size` + `fun_read_file_in_memory` onto
  `fun_file_open` / `fun_file_size_of` / `fun_file_read_whole` /
  `fun_file_close`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `config`: the "Environment Fallback Memory Safety" requirement still names
  the deleted `fun_platform_read_text_file()` helper; its wording is updated to
  describe the direct raw-syscall `/proc/self/environ` read while preserving the
  memory-safety contract unchanged.

## Impact

- **Arch/config** (`arch/config/{linux,windows}-amd64/env.c`): three internal
  helpers removed; the Linux `/proc/self/environ` fallback read is inlined with
  raw syscalls. No public header or caller outside the config module referenced
  these helpers (`src/config/*` already migrated; no stale prototypes remain
  there).
- **Tests**: `tests/config` loses the two `test_file_access_*` units; the env
  fallback regression test (`test_env_fallback_linux-amd64.c`) is unaffected
  except for a stale comment.
- **TLS** (`src/tls/tls_roots.c`): `read_whole_file` switches to the handle API;
  `TLS_PEM_MAX_FILE` cap and NUL-termination are preserved.
- **Demos** (`untar`, `gzip-decompress`, `pem-inspect`): whole-file reads switch
  to the handle API; `pem-inspect` keeps its `DEMO_MAX_FILE` cap and
  empty-file/NUL-termination behaviour.
- **Vendoring**: `fundamental-cli` re-vendored and smoke-tested; no
  `fundamental-cli` source change is expected because it does not call the
  deleted helpers.

## Non-Goals

- `fun_file_size` (filesystem), `fun_read_file_in_memory`, the one-shot
  `Read`/`Write`/`Append` structs, and all `arch/file` strategy units stay; only
  the listed call sites stop using them.
- `gguf`'s private mmap is untouched.
- File/stream module behaviour is unchanged (already landed).
- The deferred Slice 6 (streaming writer) and Slice 7 (lazy INI) are out of
  scope.