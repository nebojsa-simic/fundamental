# Design: config-ini-remove-and-diagnostics

## Context

See `proposal.md` - Why and `specs/config/spec.md` for the requirements. Current
state that shapes the design:

- `include/fundamental/config/config.h` exposes `Config` (opaque lazy stream
  pointer), `fun_config_set_ini()` and `fun_config_for_each_ini()`; there is no
  remove API and no public line/record type.
- `src/config/config.c` owns the lazy `ConfigIniStream` (open, change-stamp
  guard, 4 KiB chunk pump, sticky failure, retired allocations, invalidation
  helper `config_ini_invalidate_after_write()`). `fun_config_for_each_ini()`
  walks the first-wins `ini_map`, so it cannot expose duplicates or ignored
  lines, and its snapshot ordering is unspecified.
- `src/config/iniParser.c` owns the incremental `IniLexer` carry buffer
  (`CONFIG_INI_LINE_MAX`), long-line discard/resync, NUL-as-EOF semantics and
  `ini_parse_line()` trimming/unquoting/bounds. It tracks no line numbers and
  returns only valid pairs.
- `src/config/iniWriter.c` owns key/value validation (`fun_ini_writer_validate_request`),
  the 4 KiB chunked two-pass `ini_scan_source()`/`ini_transform_source()`,
  temporary-file atomic replacement, error mapping
  (`fun_ini_writer_map_error()`) and test seams (`FunIniWriterOps`,
  `fun_config_set_ini_with_ops()`). Every config build script already compiles
  `iniParser.c`, `iniWriter.c`, `config.c` and the file/arch units that
  `config.c` uses for lazy reads, so no new C source unit is needed.
- Existing tests in `tests/config` use the portable write fixture
  (`ini_write_fixture_{windows,linux}-amd64.c`), `FUN_INI_TEST_SEAMS` fault
  hooks and the existing unreadable/symlink/FIFO fixtures.

## Goals / Non-Goals

**Goals:**

- Add `fun_config_remove_ini()` by reusing the existing writer's validation,
  streaming scan, atomic replacement, error mapping and lazy stream
  invalidation; add a delete transform without whole-file buffering.
- Add one shared line-record lexer so the reader and the new scanner agree on
  bounds, CRLF, NUL, cap and line-too-long resync, while the scanner reports
  1-based physical line numbers, duplicates in file order and ignored reasons.
- Add `fun_config_validate_ini()` as a thin filter over the scanner that reports
  duplicates and problem ignored lines, keeping blank/comment/valid lines out.
- Keep `fun_config_for_each_ini()` and `fun_config_set_ini()` behaviour
  unchanged and keep the public `Config` layout and error-code set unchanged.

**Non-Goals:**

- No manifest/dependency-specific validation or message formatting in the
  config library; callers format `fun.ini:<line>: ...` from the issue records.
- No change to the first-wins cascade, write matching for `set_ini`, or
  `for_each_ini()` (it still skips duplicates, comments, blank and ignored
  lines).
- No new error codes, new C source units, new arch-layer code or build-script
  source-list edits.
- No caching of scan/validation results and no refresh of the cascade cache
  after remove (same stale-snapshot contract as `set_ini`).

## Decisions

### D1. Public API shape and names

Add to `include/fundamental/config/config.h` (C, matching existing typedef
style and `CanReturnError` results):

```c
typedef enum {
	FUN_CONFIG_INI_RECORD_ENTRY = 0,
	FUN_CONFIG_INI_RECORD_IGNORED,
} FunConfigIniRecordKind;

typedef enum {
	FUN_CONFIG_INI_IGNORED_BLANK = 0,
	FUN_CONFIG_INI_IGNORED_COMMENT,
	FUN_CONFIG_INI_IGNORED_MALFORMED,
	FUN_CONFIG_INI_IGNORED_EMPTY_KEY,
	FUN_CONFIG_INI_IGNORED_KEY_TOO_LONG,
	FUN_CONFIG_INI_IGNORED_VALUE_TOO_LONG,
	FUN_CONFIG_INI_IGNORED_LINE_TOO_LONG,
} FunConfigIniIgnoredReason;

typedef struct {
	FunConfigIniRecordKind kind;
	size_t line;       /* 1-based physical line number */
	String key;        /* ENTRY: parsed key; NULL for IGNORED */
	String value;      /* ENTRY: parsed value; NULL for IGNORED */
	bool duplicate;    /* ENTRY: earlier entry has same key */
	FunConfigIniIgnoredReason reason; /* IGNORED reason */
} FunConfigIniLine;

typedef bool (*FunConfigIniLineFn)(const FunConfigIniLine *line, void *context);

CanReturnError(size_t)
	fun_config_for_each_ini_line(Config *config, FunConfigIniLineFn each,
								 void *context);

typedef enum {
	FUN_CONFIG_INI_ISSUE_DUPLICATE_KEY = 0,
	FUN_CONFIG_INI_ISSUE_MALFORMED_LINE,
	FUN_CONFIG_INI_ISSUE_EMPTY_KEY,
	FUN_CONFIG_INI_ISSUE_KEY_TOO_LONG,
	FUN_CONFIG_INI_ISSUE_VALUE_TOO_LONG,
	FUN_CONFIG_INI_ISSUE_LINE_TOO_LONG,
} FunConfigIniIssueKind;

typedef struct {
	FunConfigIniIssueKind kind;
	size_t line;   /* 1-based physical line number */
	String key;    /* duplicate issue: repeated key; NULL otherwise */
} FunConfigIniIssue;

typedef bool (*FunConfigIniIssueFn)(const FunConfigIniIssue *issue,
									void *context);

CanReturnError(size_t)
	fun_config_validate_ini(Config *config, FunConfigIniIssueFn each,
							void *context);

boolResult fun_config_remove_ini(Config *config, String key);
```

Rationale: `for_each_ini_line` mirrors `for_each_ini` (visitor + context,
`false` stops early, count includes the stopping record); a flat record struct
with `kind` keeps the common `line` field visible and avoids union/allocator
complexity. `validate_ini` has its own issue enum because duplicates are not
scanner "ignored" lines and blank/comment are deliberately excluded. An
alternative of returning a heap array was rejected: callbacks avoid library
allocation/capacity limits and let callers format errors as they stream.

### D2. Shared line-record lexer in `iniParser.c`

Refactor `iniParser.c` so line classification has a single owner:

- Add a shared classifier for a NUL-terminated line buffer that returns either
  an entry (`key`, `value`) or an ignored reason. Only for a `\n`-terminated
  line, the trailing `\r` of a CRLF ending is removed before classification
  (so `\r\n` and whitespace + `\r\n` lines are BLANK). Classification then
  matches `ini_parse_line()`/`ini_trim()`: skip leading spaces/tabs; BLANK at
  NUL; comment for first non-blank `;`/`#`; no `=` is MALFORMED; split at the
  first `=`; trim both key and value with `ini_trim()` semantics (leading
  spaces/tabs, trailing spaces/tabs/`\r`); strip one surrounding quote pair
  from the value; trimmed key empty is EMPTY_KEY; trimmed key length >
  `CONFIG_INI_KEY_MAX`; trimmed/unquoted value length > `CONFIG_INI_VALUE_MAX`.
  A final unterminated line therefore follows the same trimming: `key =
  value\r` is an ENTRY with value `value`, `key = \r` is an ENTRY with an empty
  value, and a line with no `=` such as a lone `\r` or spaces + `\r` is
  MALFORMED (not BLANK). Existing `ini_parse_line()` becomes a thin wrapper over
  this classifier, so the lazy reader / `fun_config_for_each_ini()` and the new
  line scanner share the exact same entry and reason rules. `set_ini` and
  remove keep the writer's separate raw-line rules
  (`ini_analyze_line`/`ini_scan_source` in `iniWriter.c`) and can still match
  overlong lines the reader cannot parse.
- Extend `IniLexer` with a 1-based `line` counter incremented when each
  physical line completes (`\n` or final flush), including discarded long
  lines, plus a `line_started` flag set when any non-NUL byte (including a
  skipped leading space/tab) is seen since the current line began. Add an
  internal record-next API returning `RECORD` / `NEED_INPUT` / `END` that fills a
  record with entry-or-ignored and the line number. A discarded overlong line
  emits `IGNORED LINE_TOO_LONG` when its `\n` arrives and, if input ends while
  still discarding, once at final finish (so a final unterminated overlong
  line is still reported). Existing `ini_lexer_next()` wraps it, consuming
  ignored records and returning only entries, so its chunk-boundary parity and
  first-wins behaviour are untouched.
- NUL keeps the reader's EOF behaviour (`stopped`): bytes before a mid-line NUL
  are flushed as that final unterminated line (record with its line number),
  and no records or line numbers are produced after the NUL. The final
  unterminated line counts as one line and is emitted once at finish when
  `line_started` is true: a whitespace-only final line (`len == 0` after
  leading-blank skipping) is `IGNORED BLANK`, distinct from an empty file or a
  file ending in `\n` where `line_started` is false and nothing is emitted.
  A trailing newline adds no extra empty line; a physical empty line between
  newlines is a BLANK record.

### D3. Scanner: independent lazy streaming pass

`fun_config_for_each_ini_line()` cannot use `ini_map` (duplicates collapsed,
ignored lines absent, early stop semantics differ). It performs its own
read-only streaming pass:

- Do not open anything at init. On call validate `config`/`each`
  (`ERROR_CODE_NULL_POINTER`); if `!config->ini_path_valid`, return success
  with count 0. Otherwise zero-initialise a local `FileHandle handle = { 0 };`
  and await `fun_file_open(&handle, config->ini_path_buf, FUN_FILE_READ,
  FILE_MODE_AUTO)`. On success create `FunFileStreamState file_state = { 0 };`
  and `FunStream stream = { 0 };` and await
  `fun_stream_from_file(&file_state, &handle, &stream)`. If stream setup fails,
  await `fun_file_close(&handle)` (best effort) and return the setup error.
  Read with awaited `fun_stream_read(&stream, read_buf, sizeof read_buf, &got)`
  in 4 KiB chunks, feeding `IniLexer` and capping total fed bytes at
  `CONFIG_INI_MAX_BYTES` exactly like the lazy pump (`take = min(got,
  remaining)`, cap sets input end and finishes the lexer).
- Handle lifetime: close the scanner's own handle with awaited
  `fun_file_close(&handle)` on every return path (success, early stop, open
  processed then read error, setup error, allocation error). If no earlier
  error exists and close fails, return that close error with the count of
  records already delivered; if an earlier error exists it takes precedence and
  the close is best-effort. When the handle never opened (absent or open
  failure) there is nothing to close.
- Classify `ERROR_CODE_FILE_NOT_FOUND`, `ERROR_CODE_PATH_INVALID` and
  `ERROR_CODE_FILE_NOT_REGULAR` from open as absent -> success, zero records
  (same absent set as the lazy reader, and non-blocking). Other open/read/
  stream-setup/close errors are returned unchanged by the scan call;
  allocation failures propagate with their exact codes (below). Do not
  requery/alert the lazy stream's change stamp and do not read or write
  `ConfigIniStream` at all: the scanner reports the current file on disk and
  leaves the cascade cache, sticky failure, handle and retired pointers
  untouched.
- Duplicate tracking (created lazily on the first ENTRY; absent/empty files
  allocate nothing): a scan-local `HashMap seen` via
  `fun_hashmap_create(sizeof(char *), sizeof(char *), 0,
  config_map_hash_string, config_map_equals_string)`. `fun_hashmap_create`
  failure carries the underlying memory error from bucket allocation (for
  example `ERROR_CODE_MEMORY_ALLOCATION_FAILED`); propagate it unchanged. For
  each ENTRY, allocate a NUL-terminated owned key copy with
  `fun_memory_allocate()` (its error propagates unchanged) and call
  `fun_hashmap_put_if_absent(&seen, &copy_ptr, &dummy)`: inserted `true` ->
  `duplicate = false` and the map keeps the pointer (freed at scan end);
  inserted `false` -> `duplicate = true` and the fresh copy is freed;
  `put_if_absent` failure returns `ERROR_CODE_HASHMAP_FULL` (map unchanged,
  per `hashmap.h`) and propagates unchanged after freeing the copy. A line
  whose duplicate lookup fails is not delivered; earlier records stay counted.
  All owned key copies are freed and the map destroyed on every return path.
- Scan/validation errors stop delivery. Result value is the number of records
  or issues delivered (including a stopping record, or records delivered
  before a mid-scan read/close/allocation error); error is non-zero on failure.
- Record `key`/`value` point into the lexer's line buffer or a callback-scoped
  copy and are valid only until `each` returns (documented in the header).
  Callers copy what they keep. This is the same callback-scoped lifetime used
  for validation issue keys.
- Why not reuse `fun_config_for_each_ini`? Its map view is lossy and unordered;
  changing it would break existing contracts. Why not read the whole file into
  memory? Keep the streaming/no-whole-buffer property and the 2 MiB cap.

### D4. Validation helper over the scanner

`fun_config_validate_ini()` calls the same scanner engine with an internal
collector visitor:

- ENTRY with `duplicate == true` -> emit `FUN_CONFIG_INI_ISSUE_DUPLICATE_KEY`
  with that entry's `line` and `key` (the later occurrence's line).
- IGNORED with `MALFORMED`, `EMPTY_KEY`, `KEY_TOO_LONG`, `VALUE_TOO_LONG`,
  `LINE_TOO_LONG` -> emit the matching issue kind with `line`.
- IGNORED `BLANK` and `COMMENT` -> skipped.
- The outer visitor's `false` propagates as early stop; count counts issues
  delivered (including the stopping issue); NULL args checked directly before
  scanning (`ERROR_CODE_NULL_POINTER`); missing/linked/non-regular/uncaptured
  path -> success 0. The collector runs through the same scanner engine, so
  it inherits lazy open, handle closing, scan read/setup/close/duplicate-map
  error pass-through (including `ERROR_CODE_HASHMAP_FULL`) with the issue
  count delivered before the error, and complete read-only isolation from the
  lazy cascade state. Issue `key` points into the entry's callback-scoped
  storage and is valid only until the outer callback returns; the header
  documents this and callers copy it to keep it.

This gives "out of the box" duplicate and malformed/ignored reporting without
formatting strings in the library; callers build `fun.ini:<line>: ...` from
`issue.line`, `issue.kind` and `issue.key`.

### D5. Remove implementation in `iniWriter.c`

Add internal `fun_config_remove_ini_with_ops(Config *, String key, const FunIniWriterOps *)`
in `src/config/iniWriter.{h,c}` (public `fun_config_remove_ini()` in
`config.c` calls it with `fun_ini_platform_default_ops()`), mirroring
`fun_config_set_ini_with_ops()` so tests can inject the same write/read/replace
failures:

- Factor key validation out of `fun_ini_writer_validate_request()` into
  `fun_ini_writer_validate_key(const char *)`; `set_ini`'s request validator
  calls it for its key half, and remove calls it for the key. NULL config/key
  -> `ERROR_CODE_NULL_POINTER`; invalid key -> `ERROR_CODE_CONFIG_PARSE_ERROR`;
  `!config->ini_path_valid` -> `ERROR_CODE_CONFIG_INI_NOT_FOUND`.
- Reuse the existing source open, `source_info`, chunked `ini_scan_source`
  matching (raw line rules including overlong lines, comments/malformed never
  matched), temp creation, metadata, flush, close, target validation, atomic
  replace, directory sync and `fun_ini_writer_map_error()` exactly as
  `set_ini`. Add a delete mode to the scan/transform: the scan records
  `matched_any` (no value equality needed); if `!matched_any`, return success
  `value = false` before `create_temp` (so no temp file and no directory write
  permission are needed). If matched, transform emits every unmatched line
  `pos..next` unchanged and omits matched lines entirely; `next` includes the
  terminating `\n` (and therefore its preceding `\r` for CRLF); for a final
  unterminated line `next = visible_end`, removing only its bytes; trailing
  bytes after a NUL are copied with `ini_emitter_to_eof(visible_end)` as in
  `set_ini`. Result value `true`, no whole-file buffer.
- Error contract is inherited from `set_ini`'s open/ops/mapper chain through
  `fun_ini_writer_map_error()`: open of a missing path or symbolic link (and
  `ERROR_CODE_PATH_INVALID` from pre-replacement `validate_target` or
  `replace_target`) -> `ERROR_CODE_CONFIG_INI_NOT_FOUND`; `ERROR_CODE_FILE_NOT_REGULAR`
  (directory/FIFO target or swap) and other read/stream/temp/validate/replace/
  sync/close failures -> `ERROR_CODE_CONFIG_INI_WRITE_FAILED`. Failures before
  replacement leave the target byte-identical and no temp left. Post-replacement
  failures follow `Post-Replacement Directory Sync Failure` and the writer's
  `done` close handling: a non-unsupported directory-sync error returns
  `WRITE_FAILED` with result value `false` although the target already holds the
  complete rewritten file (unsupported `EINVAL`/`ENOTSUP`/`EOPNOTSUPP`/`ENOSYS`
  is tolerated as success), a source-close failure after replacement returns
  `WRITE_FAILED` with value `false` and the complete result in place, and a
  retry of the same key is a no-match `false` with no temp, replacement or sync.
  Note: the explore summary grouped non-regular targets with
  `ERROR_CODE_CONFIG_INI_NOT_FOUND`, but existing `fun_config_set_ini()` maps
  `ERROR_CODE_FILE_NOT_REGULAR` to `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
  (`iniWriter.h` map contract and `Distinguishable Write Failures` /
  `INI Target Must Be a Regular File`). "Same error contract as set_ini" is
  binding, so remove follows the existing mapping.

### D6. Remove lazy stream invalidation

`fun_config_remove_ini()` mirrors `fun_config_set_ini()`: after the writer
returns success (`error` ok, whether `value` is `true` or `false`), and when
`config->ini_stream` exists, call `config_ini_invalidate_after_write(stream,
result.value)`. No-match success therefore also closes an open handle, keeps a
complete/absent cache stale and resets an incomplete cache to reopen on the
next miss, matching `set_ini`'s successful no-op write. Failed removals return
before invalidation, leaving stream/cache/position untouched. A close failure
returns the close error with `value = false` and the same sticky/retry state as
`set_ini` (helper already does this). Invalidating on no-match was chosen over
skipping invalidation for consistency with the settled "same stream
invalidation as set_ini" rule and one shared path.

### D7. Tests and seams

Add compile-guarded scanner fault seams under `FUN_INI_TEST_SEAMS` in
`config.c`, declared in `configInternal.h` and reset by the existing
`fun_config_test_reset_ini_seams()` (same counter pattern as the lazy seams):
`fun_config_test_fail_scan_setup(int fail_count, ErrorResult error)` (fails
`fun_stream_from_file`), `fun_config_test_fail_scan_read(int fail_count,
ErrorResult error)` (fails `fun_stream_read`),
`fun_config_test_fail_scan_close(int fail_count, ErrorResult error)` (fails
close on the scanner handle), and
`fun_config_test_fail_scan_duplicate(int stage, int fail_count,
ErrorResult error)` with stage 0 map create, 1 key-copy allocation, 2
`fun_hashmap_put_if_absent`; the seam returns `error` unchanged so tests can
assert `ERROR_CODE_HASHMAP_FULL` for stage 2 and a memory error for 0/1.

- Extend `tests/config/test_config.c` and the existing `ini_write_fixture_*`
  for real-file removal: duplicates, empty-value `k =`/`k=` lines, unterminated
  final line, mixed EOL, NUL tail, empty result, NULL `Config`/key, every
  dialect-invalid key (no temp created), uncaptured path and
  missing/link/FIFO/dir errors, target removed or swapped for symlink/dir/FIFO
  before replacement mapping to NOT_FOUND/WRITE_FAILED, raw-line overlong-key
  removal, non-matching set (`fundamental_extra` prefix key, indented comment
  and malformed `fundamental` line stay byte-identical while the matching line
  is removed), no-match without directory write permission, stale/reopen/
  sticky-clear invalidation and split close-failure cases; ops-injected
  read/temp/validate/replace failures; successful removal leaves no temporary
  file and preserves target metadata/ACL rules; temporary file basename
  `.funi-<pid>-<attempt>.tmp` with a pre-existing candidate file/symlink
  treated as a collision without modification/following; post-replacement
  non-unsupported directory-sync failure (WRITE_FAILED, complete removal
  result in target, no temp, retry same key returns false without
  temp/replacement/sync), unsupported sync tolerated as success, and
  source-close failure after replacement returning WRITE_FAILED with value
  false and complete result.
- Scanner tests in `test_config.c` using a fixture INI next to the test
  executable: mixed file record sequence and line numbers, duplicate flags
  including 3rd occurrence and case-sensitive `Host`/`host`/`Host`, all ignored
  reasons, CRLF blank, whitespace-only unterminated final BLANK vs empty file,
  final unterminated `key = value\r` ENTRY value `value`, lone-CR/spaces+CR
  MALFORMED (not BLANK), long-line resync and next-line numbering, final
  unterminated overlong LINE_TOO_LONG, mid-line NUL partial final ENTRY and
  stop, NUL at line start, 2 MiB cap, early stop counts, NULL args, lazy open
  proof (nothing opened at init; atomic replacement before first scan
  observed), absent for missing/symlink/FIFO/directory/uncaptured paths,
  unreadable open error, scanner setup/read/close seam failures (handle
  closed, count before error, close-error precedence), duplicate-map seams for
  stages 0/1/2 with exact error codes and count equal to records delivered
  before the failing line, cache/sticky-state isolation, retired INI pointers
  from an in-place reload still valid after scanning, and copied record
  key/value strings surviving the scan.
- Validation tests in `test_config.c`: duplicate on later occurrences only
  (scanner reports both lines), malformed/empty-key/overlong issues with line
  numbers, comments/blanks filtered, `key` carried for `fun.ini:<line>: ...`,
  clean file has zero issues and invokes the visitor never, third duplicate,
  early stop count, NULL args, absent paths (missing/symlink/FIFO/directory/
  uncaptured), unreadable open error, scanner error after one delivered issue
  (`fun_config_test_fail_scan_read`) yielding that error and count 1,
  stream-setup failure pass-through via `fun_config_test_fail_scan_setup`
  (zero issues, handle closed, lazy state unchanged), close-failure
  pass-through via `fun_config_test_fail_scan_close` (close error with issues
  delivered count, earlier error precedence), duplicate-map allocation failure
  pass-through, copied issue-key survival, retired INI pointers still valid
  after validation, and lazy-state isolation.
- Add a lexer split-boundary parity test for the record API alongside the
  existing `Incremental INI Lexer Parity` tests to prove the lazy reader and
  scanner share rules at every byte split, plus record tests for a mid-line
  NUL, final whitespace-only line, final `key = value\r` / lone-CR line,
  final overlong line and discarded line resync.

## Risks / Trade-offs

- [Refactoring `IniLexer` to emit records could change reader behaviour] ->
  Keep `ini_lexer_next()` a wrapper over the record API, keep existing lexer
  parity tests unchanged, and add record-level tests at every byte split,
  CRLF split, NUL, cap and overlong-line cases.
- [Line numbers drift on discarded overlong lines, a mid-line NUL partial
  final line, a whitespace-only final line or an overlong unterminated final
  line] -> Increment the line counter at physical line completion in the lexer
  (including discard completion and final flush), track `line_started` for the
  whitespace-only case, and test each case and the line number after a
  discarded line.
- [Scanner misses handle cleanup or hides its own setup/read/close/duplicate-map
  error codes] -> Close the scanner handle on every return path, keep the
  first error, propagate exact allocation/`ERROR_CODE_HASHMAP_FULL` codes, and
  verify each path through the new `FUN_INI_TEST_SEAMS` scanner seams.
- [Scanner allocation for duplicate tracking could be mistaken for a sticky
  lazy failure] -> Scanner is an independent read-only pass; allocation errors
  return on the call only and never touch `ConfigIniStream` state. Tests assert
  lazy state is unchanged.
- [Delete transform corrupts the preceding line's EOL or a CRLF ending] ->
  Delete `pos..next` ranges using the existing line scan, preserve bytes after
  NUL via `ini_emitter_to_eof`, and test CRLF, LF, unterminated last line,
  all-lines removal and NUL-tail cases.
- [No-match remove invalidates the lazy handle unexpectedly] -> Documented and
  tested as identical to a successful `set_ini`; cached values are unchanged
  by invalidation anyway and reopen semantics match a successful write.
- [Non-regular target error code differs from the explore shorthand] ->
  Follow the existing `set_ini` mapping (`WRITE_FAILED` for non-regular,
  `NOT_FOUND` for missing/link/uncaptured) as encoded in the delta spec.

## Migration Plan

Additive public API; no migration required. Existing callers of
`fun_config_set_ini()` and `fun_config_for_each_ini()` compile and behave
unchanged; `Config` layout and error codes are unchanged. Update
`include/fundamental/config/config.h` documentation and
`.opencode/skills/fundamental-config.md`, then run the Windows and Linux suites,
format check and build-script check before re-vendoring into
`../fundamental-cli`.
