# Design

## Context

See `proposal.md` for motivation. The current write path in `src/config/config.c` reads the whole target into a 64 KiB allocation, transforms it in memory with `fun_ini_set_line()` in `src/config/iniParser.c`, and rewrites the target with `FUN_FILE_WRITE | FUN_FILE_REQUIRE_EXISTING | FUN_FILE_TRUNCATE` followed by `fun_file_write_at()`. There is no public or internal replace primitive today.

The existing file-handle API provides strict no-follow reading, positioned reads and a Windows share-delete open that permits replacement while a source handle is open. `FileHandle` exposes only a platform-private `native_handle` field and no public metadata accessor. The write path therefore adds an internal, non-public accessor in the file architecture layer and a small platform seam for temp-file creation, replacement and directory sync.

Spikes established the platform behaviour this design relies on:

- Windows MinGW: `ReplaceFileW` succeeds with the share-delete/overlapped source handle open, preserves the hidden attribute and ACLs, and fails without creating the target when it is missing. `MoveFileExW` is not suitable: it fails with an open handle, creates a missing target, and does not preserve attributes.
- Linux WSL gcc: `rename` succeeds with the source fd open and makes the path refer to the new inode; it does not preserve mode (`0640` became `0644`), while `fchmod` restores `0640`. Renaming over a symlink replaces the link itself, so links and non-regular paths must be refused before any write. Directory `fsync` succeeds in the spike; the verification runner is non-root uid 1000 on Linux.

## Goals / Non-Goals

**Goals:**

- Stream the source through a line transform into a same-directory exclusive temporary file, flush it, then atomically replace the target.
- Lift the 64 KiB write cap without changing the read/parse `CONFIG_INI_MAX_BYTES` bound.
- Rewrite every matching line for a duplicated key while leaving already-equal lines byte-identical.
- Preserve all existing validation, quoting, formatting, line-ending, NUL/dead-suffix, no-op, symlink/non-regular refusal and stale-snapshot rules, plus raw matching for lines the reader cannot parse.
- Leave the target byte-identical on every failure before replacement and clean up the temporary file on every failure path.
- Keep all platform-specific code under `arch/` with portable internal wrappers and no new public API.

**Non-Goals:**

- Lazy INI loading (slice 7), any change to the read/parse cap, or changes to the CLI/environment cascade.
- A new public config writer API or a public filesystem replace/move API.
- Locking against concurrent external modifications of the target.
- Preserving Linux extended attributes or ACLs (only mode bits are specified; Windows attributes/ACLs are preserved by `ReplaceFileW`).

## Decisions

### D1. Internal modules, ops interface and ownership

Add `src/config/iniWriter.c` and internal header `src/config/iniWriter.h` (not under `include/`). Platform implementations live in `arch/config/windows-amd64/iniReplace.c` and `arch/config/linux-amd64/iniReplace.c`, with a platform-internal header for the Linux error classifier used by tests.

The portable writer (`iniWriter.c`) is the single owner of request validation (`fun_ini_writer_validate_request`, moving `cfg_key_is_writable`/`cfg_value_is_writable` out of `config.c`), value quoting/encoding (`fun_ini_writer_encode_value`, moving the former `iniParser.c` write-path helpers), raw line matching, the two-pass scan/transform, source open/read through the existing `fun_file_open`/`FunFileStreamState`/`FunStream` read APIs, no-op short-circuit, temp orchestration order, central error mapping and cleanup. `config.c` keeps only the public `fun_config_set_ini()` wrapper that calls `fun_config_set_ini_with_ops(config, key, value, fun_ini_platform_default_ops())`.

`fun_ini_writer_map_error(ErrorResult)` is called **only** on results returned by platform ops (`source_info`, `read_source`, `create_temp`, `write_temp`, `flush_temp`, `apply_metadata`, `close_temp`, `validate_target`, `replace_target`) and never on request validation (`ERROR_CODE_NULL_POINTER`, `ERROR_CODE_CONFIG_PARSE_ERROR`), `config->ini_path_valid` checks (`ERROR_CODE_CONFIG_INI_NOT_FOUND`), `allocate`/`deallocate` results, or writer-created errors; those are returned unchanged. Platform ops return platform/file `ErrorResult` codes, never config codes: missing path -> `ERROR_CODE_FILE_NOT_FOUND`; symbolic link -> `ERROR_CODE_PATH_INVALID`; non-regular target -> `ERROR_CODE_FILE_NOT_REGULAR`; access denied -> `ERROR_CODE_PERMISSION_DENIED`; closed/broken native handle -> `ERROR_CODE_FILE_NOT_OPEN`; unclassified I/O -> `ERROR_CODE_FILE_IO_FAILED`. Mapping: `ERROR_CODE_NO_ERROR` stays success; `ERROR_CODE_FILE_NOT_FOUND` and `ERROR_CODE_PATH_INVALID` become `ERROR_CODE_CONFIG_INI_NOT_FOUND`; every other platform/file error (including `ERROR_CODE_FILE_NOT_REGULAR`, `ERROR_CODE_PERMISSION_DENIED`, `ERROR_CODE_FILE_IO_FAILED`, `ERROR_CODE_FILE_NOT_OPEN`, `ERROR_CODE_FILE_INVALID_ARGUMENT`, `ERROR_CODE_PATH_TOO_LONG`, `ERROR_CODE_FILE_EOF`) becomes `ERROR_CODE_CONFIG_INI_WRITE_FAILED`. Defensively, if `fun_ini_writer_map_error()` is handed `ERROR_CODE_CONFIG_INI_NOT_FOUND`, `ERROR_CODE_CONFIG_PARSE_ERROR`, `ERROR_CODE_NULL_POINTER`, `ERROR_CODE_MEMORY_ALLOCATION_FAILED` or `ERROR_CODE_MEMORY_OPERATION_FAILED`, it returns that code unchanged; allocation errors otherwise never traverse the mapper. The arch wrapper supplies the platform primitives below:

```c
typedef struct {
	uint64_t dev, ino;       /* Linux st_dev/st_ino */
	uint32_t volume_serial;  /* Windows */
	uint64_t file_index;     /* Windows */
	uint32_t mode;           /* Linux st_mode & 07777 */
	uint32_t uid, gid;       /* Linux */
	bool has_posix_metadata;
} FunIniSourceInfo;

typedef struct {
	char path[CONFIG_INI_PATH_MAX];
	intptr_t native; /* fd or HANDLE while open */
	bool open;
	bool created;
} FunIniTemp;

typedef enum {
	FUN_INI_DIR_SYNC_OK = 0,
	FUN_INI_DIR_SYNC_UNSUPPORTED,
	FUN_INI_DIR_SYNC_FAILED,
} FunIniDirSyncStatus;

typedef struct {
	void *context;
	ErrorResult (*source_info)(FileHandle *source, void *context,
							   FunIniSourceInfo *out);
	ErrorResult (*read_source)(FileHandle *source, uint64_t offset, void *dest,
							   size_t cap, size_t *got, void *context);
	ErrorResult (*create_temp)(FileHandle *source, const char *target_path,
							   void *context, FunIniTemp *out);
	ErrorResult (*write_temp)(FunIniTemp *temp, const void *data, size_t len,
							  void *context);
	ErrorResult (*flush_temp)(FunIniTemp *temp, void *context);
	ErrorResult (*apply_metadata)(FunIniTemp *temp,
								  const FunIniSourceInfo *source,
								  void *context);
	ErrorResult (*close_temp)(FunIniTemp *temp, void *context);
	ErrorResult (*validate_target)(const char *target_path,
								   const FunIniSourceInfo *source,
								   void *context);
	ErrorResult (*replace_target)(FunIniTemp *temp, const char *target_path,
								  void *context);
	FunIniDirSyncStatus (*sync_directory)(const char *target_path,
										  void *context);
	void (*remove_temp)(FunIniTemp *temp, void *context);
	MemoryResult (*allocate)(size_t size, void *context);
	void (*deallocate)(Memory memory, void *context);
	void (*on_before_replace)(const FunIniTemp *temp,
							  const char *target_path, void *context);
} FunIniWriterOps;

const FunIniWriterOps *fun_ini_platform_default_ops(void);
boolResult fun_config_set_ini_with_ops(Config *config, String key,
									   String value,
									   const FunIniWriterOps *ops);
ErrorResult fun_ini_writer_validate_request(const char *key,
											const char *value);
ErrorResult fun_ini_writer_map_error(ErrorResult error);
```

`fun_ini_platform_default_ops()` is implemented by each `arch/config/<platform>/iniReplace.c`; `fun_config_set_ini()` passes it, and `on_before_replace` is NULL in production. Tests include the internal header and pass a copy of the default table with individual callbacks replaced (failing `read_source`, `write_temp`, `flush_temp`, `replace_target`; returning `FUN_INI_DIR_SYNC_UNSUPPORTED` or `FUN_INI_DIR_SYNC_FAILED` from `sync_directory`; a spy/failing `allocate`; a blocking or inspecting `on_before_replace`). Test-only seam declarations/definitions (`on_before_replace`, the Linux owner test mode/capture) are compiled only when `FUN_INI_TEST_SEAMS` is defined, as it is in the `tests/config` build scripts; production builds omit them (the internal `fun_config_set_ini_with_ops()` entry point stays available to `config.c` and tests).

This keeps ownership explicit: the arch wrapper owns each platform primitive, including `replace_target` and `sync_directory`; the portable writer owns the orchestration that calls `replace_target` and then `sync_directory`. A test injecting a directory-sync failure replaces `ops->sync_directory` with a stub returning `FUN_INI_DIR_SYNC_FAILED`/`FUN_INI_DIR_SYNC_UNSUPPORTED`; the real platform `replace_target` has already run, so the failure occurs after rename exactly as production does.

Every build script that compiles `src/config/config.c` must also compile the new source units on Windows and Linux. The affected scripts are `tests/config`, `tests/startup`, `tests/http`, `tests/logging` (Windows only), `tests/network`, `tests/network-server`, and demos `github-fetch`, `ini-config`, `network-server`, `object-pool` and `shutdown`.

Alternative considered: extend the public file-handle API with exclusive-create/replace. Rejected because other file APIs and public replace APIs are out of scope, and the feature is INI-specific.

### D2. Source metadata and identity without new public API

`FileHandle` has no metadata accessor and `native_handle` is platform-private. Add an internal accessor in the existing arch/file units (not under `include/`, no public API):

```c
/* arch/file/{platform}/fileHandle.h */
typedef struct {
	uint64_t dev;
	uint64_t ino;
	uint32_t volume_serial;
	uint64_t file_index;
	uint32_t mode;
	uint32_t uid;
	uint32_t gid;
	bool has_posix_metadata;
} FileHandleIdentity;

ErrorResult file_handle_identity(FileHandle *h, FileHandleIdentity *out);
```

Implementation lives in the existing `arch/file/{linux-amd64,windows-amd64}/fileHandle.c`:
- Linux: raw `fstat` on `h->native_handle`, requiring a regular file; fills `st_dev`, `st_ino`, `st_mode & 07777`, `st_uid`, `st_gid`, `has_posix_metadata = true`; zeroes `volume_serial` and `file_index`.
- Windows: `GetFileInformationByHandle` on `(HANDLE)h->native_handle`, requiring `FILE_TYPE_DISK`; fills `volume_serial` and packed `file_index`; zeroes `dev`, `ino`, `mode`, `uid`, `gid` and sets `has_posix_metadata = false`.
- Closed handle returns `ERROR_CODE_FILE_NOT_OPEN`; null returns `ERROR_CODE_NULL_POINTER`.
- Windows exposes a minimal internal `file_handle_native()` accessor in `arch/file/windows-amd64/fileHandle.{c,h}` that returns the open native handle value without adding any library dependency; `arch/config/windows-amd64/iniReplace.c` (a config-only unit) uses `GetSecurityInfo` on it to copy the source file's DACL (the read handle's `GENERIC_READ` access already includes `READ_CONTROL`). This keeps advapi32 out of the universally linked `fileHandle.c` and avoids opening the target path again or touching `native_handle` from outside arch/file. A test-only `file_handle_directory_identity()` helper, compiled only with `FUN_INI_TEST_SEAMS`, lets the Windows fixture verify non-regular directory identity without touching `native_handle` in test files.

The arch/config `source_info` op calls `file_handle_identity(source, ...)` and copies every field into `FunIniSourceInfo` (Linux uses `dev`/`ino`/`mode`/`uid`/`gid`; Windows uses `volume_serial`/`file_index`). The source was opened via `fun_file_open(..., FUN_FILE_READ, FILE_MODE_AUTO)`; the writer never dereferences `native_handle` itself. Existing build scripts already compile `fileHandle.c`; no build-script addition is needed for this accessor.

### D3. Two-pass streaming transform with bounded line state

The writer runs two streaming passes over the same opened source handle:

1. **Scan pass:** read fixed 4 KiB chunks through `ops->read_source` (default: `fun_file_read_at` at explicit offsets), processing the visible prefix up to the first NUL byte or EOF. Track whether any line matches the key, whether all matching lines already read back as the requested value, the dominant line-ending counts (CRLF versus LF-only) and whether the visible text ends with a line ending. Halting matching and counting at the first NUL preserves current visible-prefix semantics; the dead suffix is not interpreted.
2. If matching lines exist and every matching line already reads back as the requested value, return success with `value = true` immediately: no temporary file is created, no directory write permission is needed, and the target is untouched.
3. Otherwise create the exclusive temporary file and run the **transform pass** from offset 0 of the same source handle. Unmatched lines stream byte-for-byte. For a matching line, the key bytes are already preserved; the writer locates the value span and trailing-whitespace boundary with a bounded lookahead over the same seekable source (using positioned reads), emits the encoded new value at the value start, and streams the preserved trailing whitespace and line ending; no whole line is buffered. Already-equal matching lines are copied byte-for-byte. With no match, append `key = value` using the dominant ending computed in the scan pass, terminating an unterminated last line as before. Bytes from the first NUL onward are copied verbatim after the visible prefix; append inserts before that dead suffix as the current implementation does.

The line transform uses raw line rules, not the reader's entry bounds: it matches a line's raw key after leading-whitespace and key-trailing-whitespace trimming even when the key exceeds `CONFIG_INI_KEY_MAX`, the value exceeds `CONFIG_INI_VALUE_MAX`, or the line exceeds `CONFIG_INI_LINE_MAX`. Raw value-token equality uses the same trim/unquote comparison for every matched line regardless of reader bounds, so an identical token on an overlong key/value/line is a no-op (no temp created) while a differing token is rewritten. An overlong-key line remains invisible to the reader; a value/line shortened within bounds may become readable after rewriting. The existing whole-buffer `fun_ini_set_line()` helper, its static helpers (`set_is_blank`, `set_value_reads_as`, `set_needs_quote_wrap`, `set_encoded_len`, `set_write_encoded`), its declaration in `iniParser.h`, and its direct `test_config_ini_set_line_unit` test/extern are removed (task 1.4); needed matching/quoting semantics move into `iniWriter.c`. The read lexer/parser in `iniParser.c` and `iniParser.h` are otherwise untouched.

Alternative considered: single-pass into temp. Rejected because it would create a temporary file for every no-op write, breaking the existing no-op contract on read-only directories. Alternative considered: re-reading into a whole-file buffer. Rejected because it reinstates the memory/cap problem.

### D4. Source classification, sequential race guard and failure mapping

Open the target for reading with the existing strict no-follow read handle. Platform open failures are returned as file codes (`ERROR_CODE_FILE_NOT_FOUND`/`ERROR_CODE_PATH_INVALID` for missing/link, `ERROR_CODE_FILE_NOT_REGULAR` for directories/FIFOs/devices, others from the file error taxonomy) and mapped by `fun_ini_writer_map_error()` to `ERROR_CODE_CONFIG_INI_NOT_FOUND` or `ERROR_CODE_CONFIG_INI_WRITE_FAILED` without creating anything. The module never creates a missing target.

Keep the source handle open across both passes. Immediately before replacement, the portable writer calls `ops->validate_target(target_path, &source_info, ctx)`, which returns platform/file codes (never config codes) for the mapper to translate:
- missing path -> `ERROR_CODE_FILE_NOT_FOUND`, temp cleaned; symbolic link -> `ERROR_CODE_PATH_INVALID`, temp cleaned; both map to `ERROR_CODE_CONFIG_INI_NOT_FOUND`;
- non-regular path -> `ERROR_CODE_FILE_NOT_REGULAR`, temp cleaned;
- Linux: `lstat` identity (`st_dev`/`st_ino`) differs from `source_info` -> `ERROR_CODE_FILE_IO_FAILED`, temp cleaned;
- Windows: attributes re-checked no-follow (reparse point refused -> `ERROR_CODE_PATH_INVALID`; non-regular -> `ERROR_CODE_FILE_NOT_REGULAR`) and `GetFileInformationByHandle` identity compared with `source_info` (`volume_serial`/`file_index`) -> mismatch is `ERROR_CODE_FILE_IO_FAILED`; `ReplaceFileW` refuses a missing target (`ERROR_CODE_FILE_NOT_FOUND`).
All non-missing/link classification failures map to `ERROR_CODE_CONFIG_INI_WRITE_FAILED` in the portable writer.

There is no portable compare-and-swap rename, so a concurrent swap between the final classification and the platform replacement remains a narrow race; config writes are not locked today. Sequential removal/swap before the classification is fully handled, and the spec states only that deliverable behavior.

### D5. Same-directory exclusive temporary file, naming and collision policy

Derive the target's directory prefix from `config->ini_path_buf` by copying through the last `/` or `\`; a target with no separator fails with `ERROR_CODE_CONFIG_INI_WRITE_FAILED`. The temporary basename is exactly:

```text
.funi-<pid>-<attempt>.tmp
```

where `<pid>` is decimal `GetCurrentProcessId()` on Windows or raw `getpid` on Linux, and `<attempt>` is decimal `0` through `63`. The maximum basename length is 6 + 10 + 1 + 2 + 4 = 23 bytes, always `<= 255`. Each attempt computes its own actual candidate basename length `basename_len = 6 + digits(pid) + 1 + digits(attempt) + 4`, so `attempt` 0–9 is one byte shorter than 10–63. The full candidate path length is `prefix_len + basename_len` excluding NUL. If that length for the attempted candidate is `>= CONFIG_INI_PATH_MAX` (260), fail with `ERROR_CODE_CONFIG_INI_WRITE_FAILED` before creation. Linux applies this same portable 260-byte limit (its `PATH_MAX` of 4096 is not the binding check); Windows applies 260 as both `CONFIG_INI_PATH_MAX` and `MAX_PATH`. Fixtures and tests use this exact formula.

Create exclusively: `CreateFileW` with `CREATE_NEW | FILE_FLAG_OPEN_REPARSE_POINT` on Windows (so an existing or dangling candidate reparse point/symlink is an "already exists" collision and is never followed); raw Linux `open` with `O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW | O_CLOEXEC` and mode `0600`. Only an exclusive-create "already exists" collision (`EEXIST`; `ERROR_FILE_EXISTS`/`ERROR_ALREADY_EXISTS`, and on Windows a pre-existing directory at the candidate path whose create reports `ERROR_ACCESS_DENIED`) advances to the next attempt. Any other create failure fails immediately as `ERROR_CODE_CONFIG_INI_WRITE_FAILED`. After 64 collisions the call fails with `ERROR_CODE_CONFIG_INI_WRITE_FAILED` without touching the target or any pre-existing candidate. A pre-existing file or symlink at a candidate is never followed or overwritten. Stale files from a crashed process normally carry a different pid, are ignored by config reads and never block later writes; a stale same-pid candidate is simply a collision and is skipped by the retry policy. A same-directory temp means changed writes require directory write permission even when the target file is writable.

### D6. Flush, metadata preservation and atomic replacement

The portable writer calls ops in this order: `create_temp` -> stream chunks via `write_temp` -> `apply_metadata` -> `flush_temp` (Linux `fsync` temp after metadata so owner/mode are durable; Windows `FlushFileBuffers`) -> `close_temp` -> `validate_target` -> `on_before_replace` (test hook only) -> `replace_target` -> `sync_directory`. Any failure before a successful `replace_target` removes the temp via `remove_temp` and leaves the target byte-identical.

- **Windows:** `apply_metadata` is a no-op. `create_temp` captures the DACL from the already-open source `FileHandle` A via `GetSecurityInfo` on the handle returned by `file_handle_native()` (a handle-based call in the config-only platform unit, never `GetNamedSecurityInfoW(target_path)`), supplies that security descriptor through `SECURITY_ATTRIBUTES` to `CreateFileW` (opened with `GENERIC_WRITE | WRITE_DAC | DELETE` and full sharing), and defensively re-applies the source DACL with `SetSecurityInfo` (protected DACL) before returning. A path swapped to a permissive file between the source open and temp creation therefore cannot broaden the temp ACL; the temp never has a broader ACL than the opened source while it exists, including failure/crash paths, and the copied descriptor is freed on every path. `create_temp` opens the temp with `DELETE` access as well, and its `SetSecurityInfo` failure path disposes/deletes through that open handle with `SetFileInformationByHandle(FileDispositionInfo)` before closing. If later cleanup finds the copied DACL lacks `DELETE` and the directory lacks `FILE_DELETE_CHILD`, `remove_temp` reopens the temp (as owner) with `WRITE_DAC | READ_CONTROL` (no read data or `DELETE` requested), verifies it is not a reparse point/directory, temporarily applies a protected DACL granting only the caller's `DELETE` right (never broadening read access), then deletes via `DeleteFileW` with a disposition-on-handle fallback; every deletion is confirmed by checking the path entry is gone and `remove_temp` only clears `created` when deletion succeeds. `replace_target` calls `ReplaceFileW(target, temp, NULL, 0, NULL, NULL)`, which preserves attributes/ACLs and requires the existing target; transient `ERROR_SHARING_VIOLATION`/`ERROR_LOCK_VIOLATION` failures are retried up to 5 attempts with short `Sleep(1 + attempt)` backoff before reporting a file error, while real access/path failures are not retried. Missing/path op errors return `ERROR_CODE_FILE_NOT_FOUND`/`ERROR_CODE_PATH_INVALID` and other failures return file codes; the portable writer maps them centrally via `fun_ini_writer_map_error()`. `sync_directory` returns `FUN_INI_DIR_SYNC_OK`. On failure the temp is removed.
- **Linux:** `apply_metadata` attempts raw `fchown(temp_fd, source_info.uid, source_info.gid)` first and ignores its failure, then applies `source_info.mode` (`st_mode & 07777`) with raw `fchmod`; `flush_temp` runs after this so metadata is synced with the file data. Unprivileged callers get caller ownership, while a privileged caller whose `fchown` succeeds preserves owner. `replace_target` performs raw `rename` in the same directory. `sync_directory` opens the parent directory and calls raw `fsync`, classifying the result: success -> `OK`; `EINVAL`, `ENOTSUP`/`EOPNOTSUPP`, `ENOSYS` -> `UNSUPPORTED` (tolerated as success by the portable writer); any other error (e.g. `EIO`, `ENOSPC`, `EDQUOT`, `EACCES`, `EPERM`) -> `FAILED`. A `FAILED` result after rename returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`; the target already holds the complete rewritten file and the temp path is gone. A retry of the same key/value is an idempotent no-op and does not call `sync_directory` again, so the directory entry remains unsynced until another operation syncs it.
- **Linux owner/fchown test seam:** platform-internal `arch/config/linux-amd64/iniReplace.h` exposes test-only controls (`fun_ini_linux_set_owner_test_mode(REAL/FAIL/PRESERVE)`;
  `fun_ini_linux_get_owner_test_capture(uid, gid, &calls)`) only when `FUN_INI_TEST_SEAMS` is defined. `REAL` uses the normal syscall and, in the test-seam build only, records the requested uid/gid/calls; `FAIL` makes `fchown` return `-EPERM` and records the requested uid/gid; `PRESERVE` records a successful `fchown` request and marks the simulated preserved owner. Platform unit tests use these hooks on the uid-1000 runner to exercise unprivileged owner-to-caller (including simulated foreign source metadata under `REAL`, asserting the request used the foreign ids while the temp owner stays the caller and mode is preserved), fchown failure still preserving mode, and privileged preservation request/ordering deterministically; an end-to-end foreign-owned fixture is additionally used when the environment can create one. Production builds with `REAL` perform the raw syscall with no capture and no seam symbols.
- **Cleanup:** track the temp path only after successful exclusive creation; on every failure before a successful rename/replace remove it best-effort. A crash may leave a stale temp.
- The Linux internal classifier (`fun_ini_linux_classify_dir_sync(long err)`) is declared in a platform-internal header so platform tests can cover `OK`, `UNSUPPORTED` and `FAILED` mappings without relying on a filesystem that fails `fsync`.

### D7. Error code, header and skill-doc cleanup

Because the 64 KiB write cap is gone, remove `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE` and `ERROR_RESULT_CONFIG_INI_WRITE_TOO_LARGE` from `include/fundamental/error/error.h`, and remove `CONFIG_INI_BUFFER_SIZE` from `include/fundamental/config/config.h`. Leave numeric code `225` unused rather than renumbering other codes. Update `config.h` prose for `fun_config_set_ini()` to describe streaming/atomic behaviour, duplicate update-all, directory/metadata/path-limit caveats, temporary naming, directory-sync policy and removal of the cap. `CONFIG_INI_MAX_BYTES` remains the read/parse bound only. Update `.opencode/skills/fundamental-config.md` to remove the stale 64 KiB cap, `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE`, last-occurrence rewrite and "no fsync" claims, and document the new behavior. The error spec does not enumerate config-specific error codes, so no error-spec delta is needed.

The repository-search check in tasks is scoped to `include/`, `src/`, `tests/`, `demos/` and `.opencode/`, excluding `openspec/changes/archive/`, the active change directory `openspec/changes/streaming-atomic-ini-writer/`, and the pre-archive `openspec/specs/config/spec.md` main spec (which is updated only when the change is archived).

### D8. Test seams, platform fixtures and verification

The internal `FunIniWriterOps` seam (D1) makes every failure point and the pre-replace observation deterministic without public API changes:

- `on_before_replace` inspects the target and asserts complete old bytes while the temp exists; after the call returns it asserts complete new bytes, deterministically covering "readers never observe partial content".
- Overriding `read_source`, `write_temp`, `flush_temp`, `replace_target` injects failures and verifies target byte-identity and temp cleanup.
- Overriding `sync_directory` to return `FAILED` or `UNSUPPORTED` verifies post-rename policy and the no-op retry (asserting no second sync call); Linux platform tests also cover the raw classifier.
- A spy `allocate`/`deallocate` runs a >2 MiB rewrite, records the largest request, and fails any request `>= 64 KiB`, proving no whole-file allocation; a separate assertion confirms no write-open `FUN_FILE_TRUNCATE` path remains (target inode/identity changes only via replacement).
- Fixture/seam declarations live in `tests/config/platform_tests.h`. New platform units `tests/config/ini_write_fixture_linux-amd64.c` and `tests/config/ini_write_fixture_windows-amd64.c` implement fixture setup/teardown and capability checks; `tests/config/test_ini_write_linux-amd64.c` and `tests/config/test_ini_write_windows-amd64.c` implement platform-specific scenarios. Following the existing `test_env_fallback` pattern, each platform build script compiles only its own fixture and scenario units: `tests/config/build-linux-amd64.sh` lists `ini_write_fixture_linux-amd64.c` and `test_ini_write_linux-amd64.c`, while `tests/config/build-windows-amd64.bat` lists `ini_write_fixture_windows-amd64.c` and `test_ini_write_windows-amd64.c` (and links `-ladvapi32` only on Windows if needed); both scripts also list the new production units.
- Fixture API covers: read-only directory for the current user, unreadable target file, POSIX mode/owner get/set, FIFO/symlink/directory/swap setup, hidden file plus DACL set/check on Windows (attribute APIs and security APIs, linking `-ladvapi32` on the Windows build script), nested near-`CONFIG_INI_PATH_MAX` directory creation, current pid and `.funi-<pid>-<attempt>.tmp` name synthesis using the exact per-attempt candidate length formula, and capability probes.
- Linux owner/fchown scenarios are made executable on the uid-1000 runner by platform-unit tests that call the `iniReplace.h` owner seam directly (`FAIL` for unprivileged/failure paths, `PRESERVE` to verify the requested uid/gid and fchown-before-fchmod/fchmod-before-fsync ordering, plus a simulated-owner check). The shared suite invokes the platform owner test function through `platform_tests.h`; an end-to-end foreign-owned fixture is used when the environment can create it, otherwise only that optional end-to-end check is skipped while the seam tests still execute.
- Skip policy: `platform_tests.h` gains a skip reporter and summary counter. Permission-denial tests are skipped when the process is root (Unix) or an administrator/elevated token (Windows) can bypass them; symlink creation is skipped when Windows lacks privilege/developer mode; FIFO is skipped on Windows (directory covers non-regular); the optional end-to-end foreign-owner fixture is skipped when the environment cannot create a target owned by another uid/gid (seam unit tests are not skipped). On the normal Linux runner (non-root uid 1000, verified) read-only directory, unreadable file, mode, FIFO, symlink and fchown-seam tests execute rather than skip.
- Windows hidden/ACL tests use `SetFileAttributesW(FILE_ATTRIBUTE_HIDDEN)` plus `GetNamedSecurityInfoW`/`SetNamedSecurityInfoW` to install a distinct DACL, then compare before/after via `GetNamedSecurityInfoW`; failed fixture setup reports an explicit skip, not a pass.

## Risks / Trade-offs

- Directory write permission is newly required for changed writes; read-only directories fail changed writes with `WRITE_FAILED` (no-ops still succeed). Mitigation: documented in `config.h`/skill/spec; failure leaves target untouched.
- Near-limit INI paths may load successfully but fail writes because the 260-byte temp path limit is reached. Mitigation: deterministic 260 check and clean `WRITE_FAILED` with target untouched.
- Linux ownership changes to the caller for unprivileged callers; fchown preservation is best-effort and only privileged/owning callers keep the original owner. Only full `07777` mode bits are guaranteed; xattrs/ACLs are not preserved. Mitigation: documented deviation; owner/fchown seam unit tests always run, while only the optional end-to-end foreign-owned fixture skips when the runner cannot create one.
- Linux directory-sync failure policy depends on filesystem error semantics; unsupported errors are tolerated to support filesystems without directory fsync. Mitigation: exact classifier list and injected tests; `FAILED` errors return `WRITE_FAILED` even though the target already has complete new content. Retrying returns a no-op and does not re-sync.
- A crash can leave a stale temp file; a reused pid can collide with it. Mitigation: exclusive create plus 64-attempt retry with deterministic `.funi-<pid>-<attempt>.tmp` names; stale files never block a write and are never read as the INI file; no recovery scan in this slice.
- Two-pass reading doubles read I/O for changed writes and is not a lock against concurrent external writers. Mitigation: sequential removal/swap is refused at validation; the narrow concurrent swap between validation and platform replacement is documented as not covered.
- Removing a public error macro and buffer-size macro is a source-compatibility break. Mitigation: called out as **BREAKING**; code 225 stays unused; in-repo consumer is re-vendored.
- Adding new source units can break link steps in any build script that forgets them. Mitigation: explicit affected-script list in proposal/tasks and full Windows/Linux test-suite verification.

## Migration Plan

Implement the internal writer, ops seam and platform units; add the internal arch/file identity accessor; wire `src/config/config.c` to the writer; remove the obsolete error/cap macros and update `config.h` plus `.opencode/skills/fundamental-config.md`; update all affected build scripts; refactor the config test capture buffers and add shared/platform tests and fixture units; run both platform suites, formatting, build-script and OpenSpec checks; re-vendor `../fundamental-cli` and run its smoke tests before pushing. Rollback is a revert of the change; no on-disk migration is needed because the INI format is unchanged.
