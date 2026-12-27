# Tasks: lazy-ini-loading

## 1. Public Config Shape, Documentation and Build-Script Impact

- [x] 1.1 Add the opaque forward declaration `struct ConfigIniStream;` and
  exactly one field `struct ConfigIniStream *ini_stream;` to `Config` in
  `include/fundamental/config/config.h`; update the struct layout/recompile
  comment and public contract prose for lazy loading and the first
  INI-consulting accessor, accessor-time sticky errors (getter cache hit
  returns cached value despite sticky failure; getter misses and INI-consulted
  `has`/`for_each_ini` report it; entry allocation failures sticky),
  getter stop/drain and cached-key `has()` drain, `set_ini` invalidation/
  no-stream first lookup/close error branches based on `FileHandle.is_open`,
  guard best-effort behavior and post-write closed-handle caveat, retired
  pointer lifetime (key and value pointers), destroy close-error branches
  based on `FileHandle.is_open` (retry only while handle remains open) and
  destroy-then-init re-initialisation rule, without adding public functions or
  error codes.
  Verify: both config test build scripts still compile after the header edit
  (`tests/config/build-windows-amd64.bat`,
  `tests/config/build-linux-amd64.sh`).
- [x] 1.2 Update `.opencode/skills/fundamental-config.md` to remove eager-load /
  initialization-INI-failure claims and document lazy open on the first
  INI-consulting accessor, accessor-time sticky errors (cached getter hit
  keeps returning cached value; misses and INI-consulted `has`/`for_each_ini`
  return sticky failure), stop-at-key vs drain for `has` (including cached
  keys) / `for_each_ini`, `ConfigIniStream` and reset-allocation retry vs
  stream I/O/entry-allocation stickiness, stream invalidation and close-error
  branches on `set_ini` (no-stream first lookup, handle still open vs reset),
  in-place modification guard limits (3 restarts, timestamp granularity,
  post-write closed-handle caveat, drvfs non-native caveat), retained key/value
  pointer lifetime, destroy close-error branches (retry only if handle remains
  open) and destroy-then-init rule.
  Verify: a scoped search of `include/fundamental/config/config.h`,
  `.opencode/skills/fundamental-config.md` and `src/config/` finds no stale
  "read eagerly" / "initialization reports INI open or read failure" claims
  (excluding archived OpenSpec changes and the active change directory).
- [x] 1.3 Confirm build-script impact is none needed: no new C source/header
  source-list entries, public symbols or libraries; the new internal header
  `src/config/configIniPlatform.h` needs no build-script entry, and the
  portable stamp wrapper is implemented in existing
  `arch/config/{linux,windows}-amd64/iniReplace.c` (not `env.c`). All 21 scripts
  that compile `src/config/config.c` already compile
  `arch/config/<platform>/iniReplace.c` and
  `arch/file/<platform>/fileHandle.c`. 13 scripts compile `env.c` without
  `config.c`; the 7 that also compile neither `iniReplace.c` nor
  `fileHandle.c` (`demos/batch-renamer`, `demos/console`, `demos/logging`,
  `demos/trace`, `tests/freestanding`, `tests/process`, `tests/stackprobe`)
  gain no `fileHandle.c` reference through `env.c`.
  Verify: inspect the script source lists (21 config.c consumers include
  `iniReplace.c` and `fileHandle.c`; the 7 scripts compiling none of
  `config.c`, `iniReplace.c` or `fileHandle.c` do not include them) and
  confirm no build-script source-list change is required.

## 2. Lazy INI Stream, Stop/Drain Semantics and Sticky Errors

- [x] 2.1 Define `struct ConfigIniStream` inside `src/config/config.c` with the
  handle, file-stream state, `IniLexer`, persistent 4 KiB read buffer, parsed
  byte total, complete/absent flags, sticky error, change stamp with `has_stamp`
  baseline, and retired-allocation list fields; remove the eager
  `config_load_ini_file()`
  call from `fun_config_init_with_ops()` so initialization only captures the
  INI path, applies portable limits and creates the empty INI map.
  Verify: compile-only for this step — both platform config test binaries
  compile cleanly (`build-windows-amd64.bat`, `build-linux-amd64.sh`); do not
  assert lazy-dependent INI tests pass until task 2.2 exists.
- [x] 2.2 Implement lazy `ConfigIniStream` allocation/open/pumping in
  `src/config/config.c`: allocate `ConfigIniStream` on the first INI-consulting
  accessor (allocation failure returned and not stored), open the captured current path with the
  existing strict `FUN_FILE_READ`/`FILE_MODE_AUTO` handle, treat
  missing/link/non-regular as absent, pump resumable 4 KiB chunks through the
  existing incremental lexer with `CONFIG_INI_MAX_BYTES` parse bound and
  first-wins store (`got == 0` EOF; EOF/cap (`take < got` or parsed total at
  cap)/absence set complete; call `fun_ini_lexer_finish()` and flush the final
  unterminated line on EOF or cap completion, not on a read/parse failure), stop
  getters as soon as the requested key is stored, drain to complete for
  `fun_config_has()` (including cached keys) and
  `fun_config_for_each_ini()` (keeping layout checks first, has drain failure
  returns false with error, for_each returns error/value 0/no visitor); guard
  check/reset allocations run before cache-hit return or sticky return; getter
  INI cache hit without a guard reset returns cached value even with sticky
  failure; a cache hit where guard detects a mismatch and reset succeeds clears
  cache/sticky and continues as a miss pumping from byte 0 (KEY_NOT_FOUND if
  key gone, never stale value); guard check only queries stamp when open handle
  has `has_stamp` true; guard stamp-query failure returns the stamp function's
  file `ErrorResult` unchanged, stores it sticky and does not fall through to
  cached hit; open-time stamp failure leaves `has_stamp` false with sticky
  error and no guard query; getter misses and INI-consulted `has`/`for_each_ini`
  return sticky failures (including open/read/stream I/O/stamp/parse/
  entry-allocation failures; `ConfigIniStream` and reset-allocation failures
  are not stored and retried, with reset-allocation failure returned even from
  cache hit/sticky path leaving old cache/handle/stream/stamp state intact);
  implement the close helper that calls `fun_file_close()`, awaits it, sets
  `handle_open = stream->handle.is_open`, returns the result error, and leaves
  stream/handle/cache/position intact on fail-leaving-open while allowing
  fail-after-reset continuation; add internal fault/test seams guarded by the
  existing build define `FUN_INI_TEST_SEAMS` (used by both config test scripts
  and existing writer/replace seams) with declarations added to existing
  `configInternal.h` for `ConfigIniStream` allocation, open/read, stream I/O,
  entry allocation (`config_store_ini_pair`), retired allocation, close seams
  modeling both fail-after-reset and fail-leaving-open outcomes, stamp-override
  and one-shot stamp-query failure (fails once then succeeds for guard-check
  recovery testing) scenarios.
  Verify: the config suite builds and existing INI tests pass; new seam helpers
  are compiled only with `FUN_INI_TEST_SEAMS` and production-like builds do
  not reference them.
- [x] 2.3 Add shared public-API tests in `tests/config/test_config.c` (using the
  existing portable fixture API for unreadable/symlink/FIFO paths and explicit
  skips only for privileged/unsupported fixtures) for: deferred open with file
  deleted after init; atomic replace before first open reading the replacement;
  CLI/environment hit not opening an unreadable INI; resumable >4 KiB chunk
  pumping with CRLF split; duplicate first-wins across chunks; absent
  missing/symlink/non-regular paths; unreadable sticky error on first and later
  accessors; cached getter hit returns cached value despite sticky failure while
  getter misses/`has`/`for_each_ini` report it; cached key mismatch reset clears
  cache/sticky and continues as a miss from byte 0 (never stale value); open-time
  stamp-query failure (`has_stamp` false, no guard query, sticky exact error,
  cached hit follows sticky rule) via one-shot seam; guard stamp-query failure
  with baseline (`has_stamp` true, exact error returned before cached hit/miss/
  sticky, then one-shot recovery covers equal-baseline cached hit vs sticky
  miss/has/for_each and different stamp reset clearing) via seam;
  entry-allocation failure sticky including cached getter hit (seam);
  `ConfigIniStream` allocation failure retry; drain
  failure zero pairs/no visitor for `for_each_ini` and false-with-error for
  `has`; cached-key `has` still drains; re-initialisation
  (destroy-then-init on same Config and fresh Config) clearing sticky errors;
  basic destroy closing the lazy handle.
  Verify: both `tests/config/test.exe` (Windows) and `tests/config/test`
  (Linux) pass with explicit skip lines only for documented fixture capability
  gaps.

## 3. `set_ini` Stream Invalidation and Close Failure

- [x] 3.1 In `src/config/config.c`, after `fun_config_set_ini()`'s call to
  `fun_config_set_ini_with_ops()` succeeds, invalidate the lazy stream per
  design D4: no-stream success leaves the next lookup to read the post-write
  file; close any open handle first via the close helper, which updates
  `handle_open` from `FileHandle.is_open`; on close error return the close
  error with `value = false`, and:
  - if `handle_open` is still true (fail-leaving-open), abort invalidation,
    store the close error sticky, leave stream/handle/cache/position intact so
    a later successful write retries close/invalidation;
  - if `handle_open` is false (fail-after-reset), proceed with normal
    invalidation (clear sticky; complete/absent stay complete old snapshot;
    incomplete reset to reopen post-write on next miss) with no
    `FILE_NOT_OPEN` retry;
  - on close success (or no open handle), normal invalidation with writer's
    result value preserved; complete/absent caches clear sticky but still
    return old cached values; incomplete streams keep cached pairs
    stale/first-wins and reopen post-write path; failed writes leave
    stream/cache/position untouched.
  Verify: `fun_config_set_ini_with_ops()` stays unchanged for existing writer
  hook tests; new invalidation behavior is exercised only through the public
  `fun_config_set_ini()` path.
- [x] 3.2 Add tests for: init -> set_ini -> first lookup reads post-write file
  (no old cached value); stop-at-key vs drain contrast (a getter for `first`
  stops before a >4 KiB gap, `set_ini(second, new)` makes later `get(second)`
  return new; `has(first)` or `for_each_ini` drains so `get(second)` stays
  old); failed validation/write leaving stream, cache and position untouched
  with later resume; complete cache stale until re-init; absence-complete
  snapshot after externally created file + successful write remains stale until
  re-init; successful write clearing a sticky error only for an incomplete
  cache with an uncached accessor reopening the post-write file (writer value
  preserved), and complete cache clearing sticky while still returning old
  cached values without re-reading; post-write in-place change undetected while
  handle is closed; close failure with handle still open
  aborting invalidation with sticky close error/value false and
  stream/handle/cache/position intact and a later successful write retrying
  close/invalidation; close failure after handle reset completing invalidation
  with close error/value false and no `FILE_NOT_OPEN` retry (seam modeling both
  fail-leaving-open and fail-after-reset outcomes); zero-stream case.
  Verify: both Windows and Linux config test binaries pass these scenarios.

## 4. In-Place Modification Guard, Retired Allocations and Destroy

- [x] 4.1 Add internal change-stamp support: `FileHandleChangeStamp` and
  `file_handle_change_stamp()` in
  `arch/file/{linux,windows}-amd64/fileHandle.{h,c}` (Linux raw `fstat` size
  and mtime/ctime sec+nsec; Windows `GetFileSizeEx` plus LastWriteTime and
  ChangeTime from `GetFileInformationByHandleEx(FileBasicInfo)`, not requiring
  them to differ), plus new internal header `src/config/configIniPlatform.h`
  declaring `ConfigIniChangeStamp` and
  `fun_platform_ini_change_stamp()` implemented in existing
  `arch/config/{linux,windows}-amd64/iniReplace.c` (do not modify `env.c`);
  handle NULL/closed errors and use only existing kernel32/raw-syscall
  primitives. No new source units, build-script edits or public headers.
  Verify: both platform config builds compile these existing units with
  `-Wall -Wextra`; compile a script that compiles `env.c` without `config.c`,
  `iniReplace.c` or `fileHandle.c` (for example `tests/process` or
  `demos/logging`) to confirm `env.o` has no `file_handle_change_stamp`
  reference; verify no build-script source list changed.
- [x] 4.2 Implement the guard in `src/config/config.c`: capture stamp at open
  and after each chunk read; compare before each INI-consulted lookup
  (including cache hits) and around chunk reads while the handle is open;
  record the stamp anew after a clean read or reset; guard/reset allocations
  run before cache-hit return or sticky return, and a retirement/replacement
  allocation failure returns the allocation error even from a getter cache hit
  or with a sticky failure present, is not stored sticky, and leaves old
  cache/handle/stream/stamp state intact for next-accessor retry; guard check
  only queries stamp when open handle has `has_stamp` true; guard check runs
  before cached-hit/miss/sticky handling, and a guard stamp-query failure
  returns the stamp function's file `ErrorResult` unchanged, stores it sticky
  and does not fall through to cached hit; open-time stamp acquisition failure
  leaves `has_stamp` false with no guard query attempted; if sticky came from
  a guard stamp failure while `has_stamp` true, a later accessor runs the guard
  check again (equal baseline -> cached hit returns cached value while
  miss/has/for_each return sticky; different stamp -> reset clears sticky;
  failure -> error returned again); on mismatch allocate the retirement
  record plus replacement empty map before
  detaching, move old entry pointers into the retired list and swap in the new
  map, reset lexer/chunk/carry/`parsed_bytes`/offset/complete/absent/sticky
  error and stamp, replay from byte 0 with exact bound
  `CONFIG_INI_GUARD_MAX_RESTARTS = 3` (initial pass plus up to 3 resets; on a
  4th required reset record the newly observed stamp into stream stamp state
  BEFORE setting sticky `ERROR_CODE_FILE_IO_FAILED` and returning it, keeping
  cache/stream state as of the last pass so an unchanged stamp on next accessor
  does not clear sticky); keep atomic replacement/rename/delete on the old
  snapshot; leave old cache intact and return the allocation error on
  retirement/replacement allocation failure without storing it; implement
  `fun_config_destroy()` per design D7 (close helper updates `handle_open` from
  `FileHandle.is_open`; on close error with handle still open release
  non-stream resources maps/retired buffers/path, report error and keep
  `ini_stream` with open handle for a later destroy retry; on close error after
  handle reset free retired buffers/stream and release maps/path, report error
  with `ini_stream` NULL and no retry; on close success free retired buffers
  and stream then maps as today; NULL no-op success).
  Verify: guard and destroy tests in task 4.3 pass, including allocation-failure,
  restart-bound and close-retry seam cases.
- [x] 4.3 Add shared tests in `tests/config/test_config.c` for: in-place rewrite
  refreshing cached keys and dropping vanished keys; a >4 KiB file shifted in
  place reparsing cleanly from offset 0; atomic replacement snapshot using
  same-size old/new files (so the WSL2 drvfs fstat quirk cannot truncate
  old-handle reads); previously returned key and value pointers (value from
  getter, key/value pointers captured via `fun_config_for_each_ini()`) remain
  readable after a reset; retirement/replacement allocation failure preserving
  old cache/handle/stream state and retrying, including when triggered from a
  getter cache hit or with a sticky failure present (returns allocation error,
  not sticky); cached getter hit with successful mismatch reset clears
  cache/sticky and continues as a miss from byte 0, never returning stale
  cached value (vanished key reports KEY_NOT_FOUND); external in-place change
  clearing a sticky error; one-shot stamp-query failure seam sequence: (a)
  open-time failure leaves `has_stamp` false, returns exact file error
  unchanged sticky, no guard query attempted, cached hit follows sticky rule,
  re-init/successful write clear; (b) guard-time failure with baseline
  `has_stamp` true on cached hit/miss/has/for_each returns exact file error
  unchanged sticky before cached-hit fallthrough; next accessor retries guard
  and with one-shot failure cleared/equal baseline cached getter hit returns
  cached value while miss/has/for_each return sticky; with different stamp
  reset clears sticky; with another query failure same error returns; re-init/
  successful write clear; exact restart-bound seam
  sequence: force mismatches so one accessor does initial pass + 3 allowed
  resets, then a 4th required reset asserts newly observed stamp recorded before
  sticky `ERROR_CODE_FILE_IO_FAILED` is set and cache/stream state equals last
  pass; next accessor with unchanged stamp sees no mismatch (cached getter hit
  returns cached value while miss/has/for_each return sticky), then a genuinely
  new stamp clears sticky via reset and re-init/successful write also clear;
  destroy freeing retired
  buffers and closing the handle, close failure with handle still open keeping
  `ini_stream`/open handle while freeing maps/retired/path with a subsequent
  successful destroy freeing the stream, and close failure after handle reset
  freeing stream/maps/retired/path and reporting error with no retry.
  Verify: both config test binaries pass with documented skips only; run the
  Linux config suite with `CFLAGS_EXTRA=-fsanitize=address` (and
  `ASAN_OPTIONS=detect_leaks=0` per the build script note) to check retired
  pointers have no use-after-free.

## 5. Integration Verification and Consumer Smoke

- [x] 5.1 Run the full suites (`run-tests-windows-amd64.bat` and
  `./run-tests-linux-amd64.sh`), the format check (`check-format.bat` /
  `./check-format.sh`) and the build-script check (`./check-build-scripts.sh`);
  verify all pass and record any explicit skips.
- [x] 5.2 Re-vendor the library into `../fundamental-cli/vendor/fundamental/`
  (clear stale vendored files first per AGENTS.md) and run
  `smoke-test-windows-amd64.bat` and `./smoke-test-linux-amd64.sh`; verify
  Windows passes and either Linux passes or the pre-existing
  `fundamental-cli#13` base limitation is recorded honestly as not caused by
  this change (this change adds no new C source files or symbols).
- [x] 5.3 Run `openspec validate "lazy-ini-loading" --strict` and verify the
  change validates cleanly before archive.

## Workflow follow-up

- Archive the completed change with `openspec archive lazy-ini-loading` and
  verify the synced `config` spec and archived change directory; do not
  hand-edit the main spec.
