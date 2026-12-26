# Proposal

## Why

`fun_config_set_ini()` still stages the whole INI file in a fixed 64 KiB buffer and rewrites the target in place by truncating it. That caps writable files and results at 64 KiB, can leave the target empty or partially written when a write fails, requires a whole-file allocation, and rewrites only the last duplicate line even though the reader keeps the first value. This is deferred slice 6 of GitHub issue #18; slices 0-5 have landed.

## What Changes

- Replace the whole-file buffer and truncate-in-place write with a streaming pipeline: source file -> line transform -> exclusively created temporary file in the target's directory -> flush -> atomic replacement.
- Lift the 64 KiB write cap. The write path SHALL NOT be subject to `CONFIG_INI_MAX_BYTES`; that 2 MiB bound remains only for the read/parse path.
- Update every matching line when a key is duplicated, so a written value reads back through the reader's first-wins semantics. Already-equal matching lines stay byte-identical.
- Preserve existing key/value validation, quoting, byte preservation (including NUL/dead suffix), dominant line-ending selection, exact-key matching, missing/symlink/non-regular refusal, stale in-memory snapshot rules, no-op behavior, and raw write matching for lines the reader cannot parse due to key/value/line bounds.
- Make failures before replacement leave the target byte-identical, clean up the temporary file on every failure path, require directory write permission, and reject a temporary path that does not fit the portable/platform path limits. Temporary names are deterministic (`.funi-<pid>-<attempt>.tmp`, up to 64 attempts).
- Preserve target metadata: Windows uses `ReplaceFileW` (attributes and ACLs preserved); Linux renames in the same directory after applying the target's `07777` mode bits and best-effort `fchown`, fsyncs the temporary file before rename and the directory after rename. Unprivileged Linux ownership becomes the caller's.
- Define Linux directory-sync failure policy: unsupported errors (`EINVAL`, `ENOTSUP`/`EOPNOTSUPP`, `ENOSYS`) succeed; other errors (for example `EIO`, `ENOSPC`) report `ERROR_CODE_CONFIG_INI_WRITE_FAILED` after the rename even though the target already holds the complete rewritten file. A retry is a successful no-op and does not sync the directory.
- **BREAKING**: remove `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE`, `ERROR_RESULT_CONFIG_INI_WRITE_TOO_LARGE`, and `CONFIG_INI_BUFFER_SIZE` because no 64 KiB rewrite cap remains. The numeric value 225 is left unused, not reassigned.
- Keep all platform-specific replacement, temp-file and metadata code under `arch/` behind portable internal wrappers; no new public writer or filesystem replace API. An internal architecture-layer handle-identity accessor supplies source identity/mode/owner without exposing `FileHandle.native_handle`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `config`: streaming and atomic INI persistence, removal of the 64 KiB write cap and rewrite-too-large error, update-all duplicate writes, multi-line byte preservation and idempotence, replacement failure semantics, metadata preservation and target reclassification before replacement, raw matching for reader-invisible lines, and temporary naming/sync policy.

## Impact

- `include/fundamental/config/config.h` — `fun_config_set_ini()` contract and removal of `CONFIG_INI_BUFFER_SIZE`.
- `include/fundamental/error/error.h` — removal of `ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE` and its result static.
- `src/config/config.c` — public `fun_config_set_ini()` wrapper delegates to the internal writer; keeps only Config/path plumbing (no validation, quoting or error mapping).
- `src/config/iniWriter.c` + new internal `src/config/iniWriter.h` — single owner of request validation (`fun_ini_writer_validate_request`), quoting/encoding, raw matching, streaming scan/transform, central error mapping (`fun_ini_writer_map_error`), ops seam and temp/replace orchestration.
- `src/config/iniParser.c` + `src/config/iniParser.h` — read lexer/parser unchanged; whole-buffer `fun_ini_set_line()`, its five write-path static helpers and its declaration are removed.
- New `arch/config/windows-amd64/iniReplace.c` and `arch/config/linux-amd64/iniReplace.c` — platform temp/replace/metadata/sync operations; Linux internal classifier and owner/fchown test-seam header for tests.
- `arch/file/{windows-amd64,linux-amd64}/fileHandle.c` and platform-internal `fileHandle.h` — internal source identity/metadata accessor; no public header changes.
- Build scripts that must list the new source units on Windows and Linux: `tests/config`, `tests/startup`, `tests/http`, `tests/logging` (Windows), `tests/network`, `tests/network-server`, `demos/github-fetch`, `demos/ini-config`, `demos/network-server`, `demos/object-pool`, `demos/shutdown` (both platforms where a script exists).
- `tests/config/test_config.c` — updated capture buffers/write tests and new integration tests; `tests/config/platform_tests.h` plus new platform fixture and scenario units `tests/config/ini_write_fixture_{windows,linux}-amd64.c` and `tests/config/test_ini_write_{windows,linux}-amd64.c`; each platform script compiles only its own platform units (`build-linux-amd64.sh` Linux units, `build-windows-amd64.bat` Windows units and optional `-ladvapi32`).
- `.opencode/skills/fundamental-config.md` — update stale write documentation (64 KiB cap, last-occurrence rewrite, removed macros, no fsync).
- `../fundamental-cli/vendor/fundamental/` — re-vendor and run consumer smoke tests after implementation.
- Deferred slice 7 (lazy INI loading) and the read/parse cap are out of scope.
