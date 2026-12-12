# Proposal

## Why

`Path` is a view over a caller-owned pointer array, but it carries no record of how large that array is. The path helpers compensate with a hidden 256-component limit, so a caller that declares a smaller array (the pre-`f5bea66` config/TLS/demo/tests call sites, and the `fundamental-cli` consumer with its 8/16/24/32-slot arrays) can have the library write past the end of its stack array. Because the overwritten slots are later dereferenced as `const char *`, the failure mode is a wild pointer, not merely corrupted data. A spike reproduced the overwrite with 64 components written into a 16-slot array.

Issue #10 proposes adding an explicit capacity to `Path` as the durable fix. Commit `f5bea66` applied only the intermediate mitigation (a shared `FUN_PATH_MAX_COMPONENTS` constant and enlarged call-site arrays), so the trap remains for every caller that forgets to match the constant. The header-inline `fun_path_from_cstr()` has the same caller/callee disagreement: `buf_size == 0` underflows `buf_size - 1` (spike reproduced an out-of-bounds copy) and an oversized path is silently truncated.

## What Changes

- **BREAKING:** `Path` gains a `size_t capacity` field — the number of pointer slots in the caller's `components` array. `count` is how many are used; `capacity` is how many exist.
- **BREAKING:** `capacity == 0` means zero writable slots. Any path-producing helper that needs a slot returns `ERROR_CODE_BUFFER_TOO_SMALL` and writes nothing (all-or-nothing; no partial output, no truncation). The zero-capacity destination is checked before its pointer, so `components == NULL, capacity == 0` is usable as a no-slot destination; a non-empty *input* Path with `components == NULL` remains `ERROR_CODE_NULL_POINTER`, and a destination with `components == NULL` and `capacity > 0` is also `NULL_POINTER`. Every caller must declare `.capacity`.
- `fun_path_from_string()`, `fun_path_join()`, `fun_path_normalize()`, `fun_path_get_parent()` and `fun_path_get_filename()` compute the result size first and bound all writes by `capacity`. The private 256-entry normalize temporary and the hidden `FUN_PATH_MAX_COMPONENTS` write cap are removed.
- `fun_path_to_string()`, `fun_path_is_valid()`, `fun_path_get_component()`, every path-producing helper and the OS-boundary converters reject a Path whose `count > capacity`, or whose `components` is NULL, before dereferencing components, so a lying input cannot cause an out-of-bounds component read.
- `fun_path_from_cstr()` rejects `buf_size == 0` and returns `ERROR_CODE_BUFFER_TOO_SMALL` instead of silently truncating a path that does not fit; it measures before copying, so a `buf_size` failure leaves the scratch buffer untouched (a component-capacity failure after a successful copy may leave the copy in that buffer).
- `fun_path_to_string()` also fixes its empty-path branch, which currently writes two bytes even when `buffer_size == 1`.
- `FUN_PATH_MAX_COMPONENTS` is retained only as the recommended array size for call sites that must accept arbitrary path depth (archive, config, TLS); it is no longer a limit the library enforces. Walk frames keep their own `FUN_WALK_MAX_COMPONENTS` bound.
- All in-repo callers (archive, config, TLS, walk, demos, tests) and the `fundamental-cli` consumer declare their real array size, and the consumer checks the new error results instead of ignoring them.
- Tests cover: overflow with a canary intact, all-or-nothing behavior, capacity-0 rejection, `count > capacity` validation, and `from_cstr` zero/oversized buffers.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `path-type`: replaces the "Path Component Capacity" requirement (hidden `FUN_PATH_MAX_COMPONENTS` cap) with a caller-declared `Path.capacity` contract, all-or-nothing write failure, and invalid-Path validation; adds `fun_path_from_cstr` buffer requirements.

## Impact

- Public API: `Path` struct layout grows by one `size_t`; behavior of all path-producing helpers changes on overflow (error instead of clamp/overflow); `fun_path_to_string()` rejects inconsistent Paths and an undersized empty-path buffer.
- Code: `include/fundamental/filesystem/path.h`, `include/fundamental/filesystem/filesystem.h`, `src/filesystem/path.c`, `src/filesystem/directory.c`, `src/filesystem/file_create.c`, `src/filesystem/walk.c`, `src/archive/extract.c`, `src/config/config.c`, `src/tls/tls_roots.c`, `demos/`, `tests/`, plus `fundamental-cli` call sites and error handling.
- Compatibility: external callers that do not set `.capacity` and use a Path as a destination receive `ERROR_CODE_BUFFER_TOO_SMALL` until they declare their array size (as an input, `count > capacity` gives `ERROR_CODE_PATH_INVALID`). This is intentional fail-closed behavior; it is documented in the header.
- No new dependencies. No arch-layer changes; builds must stay green on Windows (MinGW gcc) and Linux (gcc).