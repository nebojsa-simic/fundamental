# Design: lazy-ini-loading

## Context

See `proposal.md` - Why. Current state that shapes the implementation:

- `src/config/config.c` reads the INI file eagerly from
  `fun_config_init_with_ops()` through `config_load_ini_file()`: it opens a
  strict `FUN_FILE_READ` `FileHandle` (`FILE_MODE_AUTO`), builds
  `FunFileStreamState`/`FunStream`, feeds a 4 KiB stack chunk to `IniLexer`
  (`src/config/iniParser.c`), stores first-wins per-entry copies allocated with
  `fun_memory_allocate()` into `ini_map`, caps parsed bytes at
  `CONFIG_INI_MAX_BYTES`, and treats missing/link/non-regular paths as absent.
  Any other open/read/stream error fails initialization.
- `Config` is public and caller-owned in
  `include/fundamental/config/config.h`; all stored key/value strings are owned
  heap copies freed by `fun_config_destroy()`. The existing pointer lifetime
  contract is "valid until `fun_config_destroy()`".
- `fun_config_set_ini()` in `config.c` delegates to
  `fun_config_set_ini_with_ops()` in `src/config/iniWriter.c`, which streams
  the rewrite into a same-directory temporary file and atomically replaces the
  target. A successful write does not refresh cached INI values today.
- `FileHandle` is platform-private; `arch/file/{linux,windows}-amd64/fileHandle.{h,c}`
  already exposes internal handle helpers (`file_handle_identity`,
  `file_handle_native`), and `arch/config/{linux,windows}-amd64/iniReplace.c`
  already includes the arch fileHandle header. `env.c` is compiled without
  `config.c` by 13 scripts; the 7 that also compile neither `iniReplace.c` nor
  `fileHandle.c` (demos `batch-renamer`, `console`, `logging`, `trace`; tests
  `freestanding`, `process`, `stackprobe`) compile none of the new symbol's
  units, so new file handle calls must not be placed in `env.c`.
- Every script that compiles `src/config/config.c` (21/21) also compiles
  `arch/config/<platform>/iniReplace.c` and
  `arch/file/<platform>/fileHandle.c`. Internal headers under `src/config/`
  need no build-script entries and follow the include convention in
  `src/config/configInternal.h` (sources in `src/config/` include by basename;
  arch/config units use `../../../src/config/<header>.h`; tests use
  `../../src/config/<header>.h`). The config test build scripts already define
  `-DFUN_INI_TEST_SEAMS`.

## Evidence

The platform spike is recorded in
`<workspace-root>/.threads/lazy-ini-loading-20261226-215524/round-00-propose/00-explore-spike-01.md`
(spike 01, 2026-12-26). Results:

- **Windows (MinGW-w64 GCC 16.2, NTFS): PASS.** A `FILE_SHARE_READ |
  FILE_SHARE_WRITE | FILE_SHARE_DELETE` read handle stayed open while a second
  handle rewrote the file: `GetFileSizeEx` + `GetFileInformationByHandleEx(...,
  FileBasicInfo, ...)` `LastWriteTime`/`ChangeTime` changed for a different-size
  rewrite and for a same-size rewrite after a 50 ms delay (`ChangeTime` often
  numerically equals `LastWriteTime` on NTFS, so detection must not require
  them to differ). `FileBasicInfo` compiles cleanly with MinGW-w64 GCC 16.2;
  `ReplaceFileW` while the read handle is open succeeds, the old handle still
  reads the old content while a fresh open reads the replacement, and
  `CloseHandle` succeeds.
- **Linux (WSL2, `/mnt/c` drvfs): PASS with caveat.** Raw `fstat` on an open
  fd observed size and `mtime`/`ctime` changes for different-size and same-size
  in-place rewrites; `rename` while the old fd is open succeeds and the old fd
  still reads old bytes while a new open reads the replacement; close succeeds.
  Caveat: on WSL2 drvfs (non-native filesystem), after `rename` replacement
  `fstat(old_fd)` reports the replacement's size/timestamps while the old fd
  still reads old content (old inode number retained). Native ext4 was not
  tested. This is a residual non-native filesystem quirk: tests stay
  deterministic with size-changing in-place rewrites or seams, and any
  atomic-replace snapshot test uses same-size old/new files so the drvfs
  `fstat` size cannot truncate old-handle reads.

## Goals / Non-Goals

**Goals:**

- Defer INI open and lexing until the first INI-consulting accessor (lookup or
  enumeration) needs the source on a cache miss; CLI/environment hits never
  touch the file.
- Stop getter pumping as soon as the requested key is stored; drain to complete
  (EOF, byte cap or absence) for `has()` and `for_each_ini()`, including `has()`
  on a cached key.
- Move INI open/read/parse failures from `fun_config_init()` to accessors with
  sticky error state; keep `ConfigIniStream` allocation failures retryable.
- Preserve the existing "keys/values valid until `fun_config_destroy()`"
  guarantee across cache resets by retiring old entry buffers until destroy.
- Detect in-place changes of the open INI file object with an internal handle
  change stamp and replay from byte 0 with bounded restarts, while keeping
  atomic replacement/rename/delete on the open object's old snapshot.
- Keep all existing parse bounds, first-wins duplicates, lexer parity, write
  semantics, public API surface and error-code set unchanged.

**Non-Goals:**

- No new public API function, public header or public `ERROR_CODE_*` constant.
- No new C source units; only edits to existing config/arch files plus one new
  internal header under `src/config/`.
- No detection of external in-place changes in atomic-replacement scenarios,
  no forcing of timestamp granularity, no locking against concurrent writers.
- No change to the write path's streaming/atomic replacement or metadata rules.
- No init cleanup code change for calling `fun_config_init()` on a live Config;
  document the destroy-then-init rule instead.

## Decisions

### D1. Public `Config` layout and opaque lazy stream state

Add exactly one field to `Config` in `include/fundamental/config/config.h`:
`struct ConfigIniStream *ini_stream;` (forward-declare the opaque struct).

`struct ConfigIniStream` is defined in `src/config/config.c` and holds all lazy
state so no new public API appears:

- `FileHandle handle; bool handle_open;`
- `FunFileStreamState file_state; FunStream stream; IniLexer lexer;`
- `char read_buf[4096];` persistent chunk buffer because the lexer's current
  chunk pointer points into it when a getter pauses mid-chunk
- `size_t parsed_bytes;` total bytes handed to the lexer (cap accounting)
- `bool complete; bool absent;` EOF/absence/byte-cap state (absence is also
  complete: zero pairs, no handle)
- `ErrorResult failure;` sticky lazy failure (code 0 = none)
- change stamp fields (`ConfigIniChangeStamp stamp; bool has_stamp;`)
- `struct ConfigIniRetired *retired;` retired-allocation list (D6)
- test-only seam state under `FUN_INI_TEST_SEAMS` (D8)

`fun_config_init_with_ops()` zero-initializes the whole `Config`, creates empty
maps as before, captures/validates `ini_path_buf` and `ini_path_valid` as
before, and stops calling the eager loader. It leaves `ini_stream` NULL. Forged
`Config` values that zero-initialize the new field remain safe: no stream means
no lazy activity until a real path lookup.

Re-initialisation is defined as `fun_config_destroy()` followed by
`fun_config_init()` on the same `Config`, or initialising a fresh `Config`.
Callers must not call `fun_config_init()` on a live `Config` without destroying
it; no new cleanup code is added to `fun_config_init()` for that misuse.

### D2. Lazy open, resumable pumping, sticky failures and close helper

On an INI-consulting accessor (getter, `has`, `for_each`) that reaches the INI
source and misses `ini_map`:

1. Allocate `ConfigIniStream` with `fun_memory_allocate()` when
   `config->ini_stream` is NULL. Allocation failure returns the allocation
   error without storing it: `ini_stream` stays NULL so the next accessor
   retries (decision: unlike other lazy failures, this is intentionally not
   sticky).
2. If the stream has a sticky `failure`, return it after the D5 guard check
   when a handle is open.
3. If `handle_open` is false and `complete` is false, open the captured path
   with `fun_file_open(&handle, ini_path, FUN_FILE_READ, FILE_MODE_AUTO)`.
   `ERROR_CODE_FILE_NOT_FOUND`, `ERROR_CODE_PATH_INVALID` and
   `ERROR_CODE_FILE_NOT_REGULAR` mean absent: set `complete = absent = true`,
   leave no handle, no error. Any other open error becomes sticky `failure`
   and is returned.
4. On open success, mark `handle_open`, build the file stream state with
   `fun_stream_from_file(&stream->file_state, &stream->handle,
   &stream->stream)` (valid handle with non-NULL state/out cannot fail), and
   capture the change stamp. On success set `has_stamp = true`; on stamp
   acquisition failure leave `has_stamp = false`, return the stamp function's
   file `ErrorResult` unchanged as sticky `failure`, and keep the open handle
   in place. With `has_stamp` false no guard stamp query is attempted (no
   baseline exists).
5. Pumping keeps the lexer's carry chunk state across calls: drain any
   unconsumed pairs from the current chunk first; when a chunk is exhausted
   and not complete, read the next chunk with `fun_stream_read()` into
   `read_buf`, clamp `take` to
   `min(got, CONFIG_INI_MAX_BYTES - parsed_bytes)`, increment `parsed_bytes`,
   feed `fun_ini_lexer_begin_chunk()`, and store each lexed pair via the
   existing first-wins `config_store_ini_pair()`. `got == 0` is EOF; `got == 0`
   or reaching the cap (`take < got` or
   `parsed_bytes >= CONFIG_INI_MAX_BYTES`) sets `complete` cleanly. On EOF or
   cap completion (not on a read/parse failure) call
   `fun_ini_lexer_finish()` and flush the final unterminated line, matching the
   eager loader's finish after any clean exit. No new path size probe is added
   and read strategy remains `FILE_MODE_AUTO`.

Getter semantics (`get_string`, `get_int`, `get_bool`, and therefore their
`or_default` wrappers): CLI and environment hits return before any INI code.
With an open handle, the D5 guard check (including its D6 reset allocations)
runs before any cache-hit return, miss handling or sticky-failure return. The
guard only queries the stamp when `has_stamp` is true; if that stamp query
fails, the getter returns the stamp function's file `ErrorResult` unchanged,
stores it sticky, and does not fall through to the cached hit. On an INI cache
hit without a guard reset, the getter returns the cached value even when a
sticky failure exists (sticky failure only blocks lookups needing unread INI
data). On an INI cache hit where the guard detects a mismatch and the reset
succeeds, cache and sticky error are cleared and the getter continues as a
cache miss, pumping from byte 0 of the current file (returning `KEY_NOT_FOUND`
if the key is gone), never returning the stale cached value. On a cache miss
it returns any sticky failure unless a guard reset cleared it, otherwise it
pumps until the requested key is stored (first-wins makes the stored value
final, so the pump can pause immediately), `complete` is set (return
`KEY_NOT_FOUND` if the key is absent), or a failure occurs (return the sticky
error). A D6 reset allocation failure is returned by the getter (even from a
cache hit or with a sticky failure present), is not stored sticky, and leaves
the old cache, handle, stream and stamp state intact so the next accessor
retries the reset.

`fun_config_has()` and `fun_config_for_each_ini()`: a CLI/environment hit
short-circuits before INI. Otherwise every INI-consulted call (including
`has()` on a cached key) runs the D5 guard check (with D6 reset allocations)
when a handle is open, returns any sticky failure unless a guard reset cleared
it, and drains to `complete` before reporting or walking; a completed/absent
cache already drains trivially. A guard stamp query failure with `has_stamp`
true returns the stamp function's file `ErrorResult` unchanged, stores it
sticky, and does not continue to sticky/drain handling; when `has_stamp` is
false no guard query is attempted. A reset allocation failure is returned like
above (not sticky, state intact, retried next accessor) before sticky/drain
handling. On drain failure `has()` returns value false with the error;
`for_each_ini()` returns the error with result value zero and calls no visitor
(and is sticky). `for_each_ini` keeps its existing NULL and map-layout checks
before touching the lazy stream, so forged invalid maps still fail as before.

Close helper (shared by D4 and D7): if `handle_open`, call `fun_file_close()`,
await it, and set `handle_open = stream->handle.is_open` (the actual handle
state after close); on success it is false, and on error it distinguishes
fail-after-reset (`is_open` false, e.g. Linux close failure or Windows
`CloseHandle` failure) from fail-leaving-open (`is_open` true, e.g. Windows
pending-ring-reference refusal). Return the close result; callers decide
whether invalidation aborts/continues (D4) or whether destroy frees/retains
the stream (D7).

### D3. Sticky error policy

- `fun_config_init()` no longer reports any INI open/read error. Only identity,
  CLI and allocation errors outside INI still fail initialization as today.
- Missing path, symlink and non-regular path are "absent" (`complete`, zero
  pairs, no error) exactly as before.
- Every lazy failure except `ConfigIniStream` allocation failure (D2 step 1)
  and the reset allocations in D6 is stored in `stream->failure` as sticky.
  This includes stamp acquisition/query failures, whose stamp function file
  `ErrorResult` is stored and returned unchanged. Sticky failures are returned
  by getter misses and every INI-consulted `has()`/`for_each_ini()` call
  (unless a guard reset clears it); a getter INI cache hit returns the cached
  value despite sticky failure except that a guard stamp-query failure with
  `has_stamp` true returns the file error first (no cached-hit fallthrough),
  and a successful mismatch reset clears cache/sticky and continues as a miss.
  Stickiness lasts until `fun_config_destroy()` + `fun_config_init()` (same or
  fresh Config), an in-place modification reset (D5), or the clearing done by
  a successful `fun_config_set_ini()` (D4). An open-time stamp acquisition
  failure leaves `has_stamp` false; no guard query is attempted without a
  baseline, so cached getter hits follow the normal sticky cache-hit rule.
  If sticky came from a guard stamp query failure while `has_stamp` true, a
  later accessor runs the guard check again: a successful query equal to
  baseline lets cached getter hits return cached values while
  misses/`has`/`for_each` return the sticky error; a query differing from
  baseline triggers reset and clears sticky; another query failure returns the
  file error again.
- Guard/reset allocation ordering: the D5 guard check runs first (including on
  getter cache hits) and D6 reset allocations occur before any cache-hit return
  or sticky-failure return. A reset allocation failure is returned to that
  accessor even from a cache hit or with a sticky failure present, is not
  stored sticky, and leaves old cache/handle/stream/stamp state intact so the
  next accessor retries the reset. When no handle is open (for example open
  failure), sticky errors stay until re-init or a successful write clears the
  stream error state.

### D4. `set_ini` stream invalidation and close failure

`fun_config_set_ini()` in `config.c` remains the public wrapper around
`fun_config_set_ini_with_ops()`. After the writer returns success:

- If `ini_stream` is NULL (no INI access before the write), nothing is
  invalidated; the first later lookup opens and reads the post-write file
  (existing reported values none).
- If `ini_stream` exists and `handle_open`, call the close helper first.
  `handle_open` is updated from the actual `stream->handle.is_open` after the
  call:
  - On close error with `handle_open` still true (Windows pending-ring-reference
    refusal leaves the handle open): **abort invalidation**, store the close
    error as sticky `failure`, leave stream/handle/cache/position intact, and
    return the write result with that error and `value = false`. A later
    successful `fun_config_set_ini()` retries close then invalidation.
  - On close error with `handle_open` false (close ran and reset the handle,
    for example Linux close failure or Windows `CloseHandle` failure): the
    handle is closed, so proceed with normal invalidation below (complete
    stays complete; incomplete resets to reopen post-write; sticky clears)
    and return the close error with `value = false`; do not retry close on an
    already-closed handle (`FILE_NOT_OPEN`).
- On close success (or no open handle, or close failure after reset): clear
  sticky `failure`. If `complete` (EOF, absent or cap reached), keep `complete`
  and old cached pairs intact; the handle stays closed. Otherwise (incomplete
  cache): keep cached pairs stale/first-wins (pointers remain valid), reset
  lexer/chunk/carry state, `parsed_bytes`, `file_state.offset`, `complete`,
  `absent` and stamp state, and leave `handle_open = false` so the next INI
  miss reopens the post-write path from byte 0; removed keys remain stale in
  cache.
- On success preserve the writer's result value (`true` = updated one or more
  lines, `false` = appended); on any close error return the close error with
  `value = false` (consistent with existing `boolResult` error convention).
- `fun_config_set_ini_with_ops()` stays a pure writer stage so existing writer
  hook tests remain focused; invalidation tests call the public
  `fun_config_set_ini()`.
- Reported-value consequences are specified in the `Stale In-Memory Snapshot
  After Write` requirement: values cached before the write stay old; complete
  or absent caches stay complete; no-stream writes are read on first lookup;
  because success closes the handle, a later external in-place change is not
  detected until reopen/re-init and old values remain reported.

### D5. In-place modification guard and internal change stamp

Internal layers:

- Add `FileHandleChangeStamp` and
  `ErrorResult file_handle_change_stamp(FileHandle *h, FileHandleChangeStamp *out)`
  to both `arch/file/{linux,windows}-amd64/fileHandle.{h,c}`. It returns
  NULL/not-open errors like `file_handle_identity`; Linux uses raw `fstat` on
  the fd with `st_size`, `st_mtime`/`st_mtime_nsec`,
  `st_ctime`/`st_ctime_nsec`; Windows uses `GetFileSizeEx` plus
  `GetFileInformationByHandleEx(..., FileBasicInfo, ...)`
  (`LastWriteTime` and `ChangeTime`); `ChangeTime` may equal `LastWriteTime` on
  NTFS so both are included but detection does not require distinct values.
  Only existing kernel32/raw-syscall primitives are used (no libc or new
  libraries).
- Add a new internal header `src/config/configIniPlatform.h` (not under
  `include/`, no build-script entry needed) declaring `ConfigIniChangeStamp`
  (size, mtime sec/nsec, ctime/change sec/nsec) and the portable wrapper
  `ErrorResult fun_platform_ini_change_stamp(FileHandle *handle,
  ConfigIniChangeStamp *out)`. Implement the wrapper in both
  `arch/config/{linux,windows}-amd64/iniReplace.c` (which already includes the
  arch fileHandle header and is compiled by all 21 scripts that compile
  `config.c`) by calling `file_handle_change_stamp()` and copying fields 1:1.
  Do not add this call to `arch/config/*/env.c`: 13 scripts compile `env.c`
  without `config.c`; the 7 that also compile neither `iniReplace.c` nor
  `fileHandle.c` (demos `batch-renamer`, `console`, `logging`, `trace`; tests
  `freestanding`, `process`, `stackprobe`) must remain unaffected.

Guard behavior in `config.c` (when `handle_open`):

- Stamp lifecycle: capture the stamp at open (setting `has_stamp` true on
  success or false with sticky error on failure) and after each chunk read;
  compare it before each INI-consulted lookup (including cache hits) and
  around chunk reads while `handle_open` and `has_stamp` are true; record the
  stamp anew after a clean read or after a reset. The guard check runs before
  cache-hit/miss/sticky handling; if its stamp query fails, return the stamp
  function's file `ErrorResult` unchanged from that accessor, store it sticky,
  and do not fall through to the cached hit. With `has_stamp` false no guard
  query is attempted because there is no baseline; open-time stamp acquisition
  failure sticky error still follows the sticky cache-hit rule. If sticky came
  from a guard stamp-query failure while `has_stamp` true, a later accessor
  runs the guard check again: successful query equal to baseline lets cached
  getter hits return cached values while misses/has/for_each return sticky; a
  successful query differing from baseline triggers reset and clears sticky;
  another query failure returns the stamp file error unchanged again.
- On mismatch: perform the reset (D6 layout) to an empty cache, zero lexer/
  chunk/carry/`parsed_bytes`/`file_state.offset`, clear `complete`, `absent`,
  `failure` and stale chunk state, record the new stamp, and pump from byte 0
  of the current file content. Old cache buffers go to the retired list (D6),
  never freed here.
- Restart bound: `CONFIG_INI_GUARD_MAX_RESTARTS = 3` means at most 3 reload
  restarts (resets) in one accessor call (initial pass plus up to 3 resets).
  When a 4th required reset is detected, record the newly observed stamp into
  stream stamp state BEFORE setting sticky `ERROR_CODE_FILE_IO_FAILED` and
  returning it, keeping cache/stream state as of the last completed pass. The
  next accessor with unchanged stamp sees no mismatch and returns sticky
  `ERROR_CODE_FILE_IO_FAILED` by the sticky rules (cached getter hits still
  return cached values; misses/has/for_each return sticky); a later genuinely
  new stamp change (or re-init/successful write) may clear sticky and reset.
  No unbounded loop. Stamp query failures during guard checks are handled as
  above/D2/D3: return the stamp function's file `ErrorResult` unchanged as
  sticky failure before cache-hit/sticky handling (keeping the open handle and
  baseline stamp state in place), with the same guard ordering and clearing
  rules.
- Atomic replace/rename/delete leaves the open object's snapshot unchanged (the
  old handle continues serving the old inode); re-init or `set_ini`
  invalidation closes/reopens the path. Best-effort limitation documented:
  same-size rewrites within filesystem timestamp granularity may go undetected;
  tests use size-changing in-place rewrites or stamp seams. WSL2 drvfs
  post-rename `fstat(old_fd)` quirk is a non-native filesystem caveat (Evidence).

### D6. Retired allocations and reset ordering

`ConfigIniRetired` is owned by `ConfigIniStream`: a linked record holding an
array of moved `{char *key; char *value;}` pointer pairs (count = old map
size), freed only by `fun_config_destroy()`. On a detected guard reset:

1. Allocate the retirement record sized for the old map entry count AND create
   the replacement empty string map via `config_create_map()` BEFORE detaching
   or mutating anything.
2. On either allocation failure, free any partial allocation created in step 1
   and return the allocation error while leaving the old map, old entries,
   handle and stream stamp/state intact (not sticky, so the next accessor
   retries the reset). Guard/reset allocations run before cache-hit return or
   sticky-failure return, so the error is returned to the accessing getter
   cache hit or `has`/`for_each_ini` call even when a sticky failure exists.
   No pointer is freed or moved.
3. On success, walk the old map to copy its key/value pointers into the
   retirement record, prepend it to `stream->retired`, swap in the new empty
   map in `Config.ini_map` (keeping `ini_map_valid`), and destroy only the old
   map's bucket storage (no entry freeing). Then reset parser/lexer/offset/
   `parsed_bytes`/flags/stamp as D5 says and replay from byte 0.

Each detected reload retains the previous snapshot's entry buffers until
destroy (per reload bounded by `CONFIG_INI_MAX_BYTES`, cumulative retention
documented). All previously returned INI pointers stay readable until
`fun_config_destroy()`, preserving the public lifetime contract.

### D7. Destroy and close-failure retry

`fun_config_destroy()`:

1. If `ini_stream` is non-NULL and `handle_open`, call the close helper, which
   updates `handle_open` from `handle.is_open` and returns the close result.
   - On close error with `handle_open` still true: free all non-stream
     resources (retired records and their key/value copies, set
     `stream->retired = NULL`; maps; path buffers/flags), keep the
     `ConfigIniStream` with its open handle (`Config.ini_stream` stays
     non-NULL, `handle_open` true), and return `voidResult.error` as the close
     error. Do NOT free the stream or its open handle.
   - On close error with `handle_open` false (close reset the handle): the
     handle is closed, so free retired records/copies, free the
     `ConfigIniStream` and set `ini_stream = NULL`, release maps/path as
     today, and return the close error; do not retry close via `FILE_NOT_OPEN`.
2. On close success (or no open handle): free every retired record and its
   stored key/value copies, free the `ConfigIniStream` object, set
   `ini_stream = NULL`, then release maps/path exactly as today and return
   success. After a successful destroy the Config is invalid.
3. A subsequent `fun_config_destroy()` on the same Config when
   `ini_stream != NULL` retries the close; if it succeeds it frees the stream
   (retired is already NULL, maps already invalid) and returns success; if it
   fails with the handle still open it reports the error again and keeps the
   stream for another retry; if the retry error leaves the handle reset, it
   frees the stream and returns that error.
4. `fun_config_destroy(NULL)` is a no-op returning success.

### D8. Test seams and test plan

Add compact internal seams in `src/config/config.c` guarded by the existing
build define `FUN_INI_TEST_SEAMS` (already passed by both config test build
scripts and used by existing writer/replace seams), not a new source file or
public API, and add their declarations to existing `configInternal.h`: inject
failure of `ConfigIniStream` allocation, lazy open, stream I/O/read, entry
allocation (`config_store_ini_pair`), retirement/replacement allocation, handle
close modeling both outcomes (fail-after-reset where `handle.is_open` and
`handle_open` end false; fail-leaving-open where they stay true), stamp-override
and a one-shot stamp-query failure seam returning a chosen file `ErrorResult`
(fails once then can succeed to test guard-check recovery) for restart-bound,
sticky-reset, stamp-failure and close-retry scenarios. Seams compile out of
production builds and are reset between tests.

Shared public-API tests go in `tests/config/test_config.c` using the existing
portable fixture API (`platform_tests.h` / fixture units) for unreadable,
symlink and FIFO paths, with explicit skip reporting only where the runner is
privileged or the OS cannot create the fixture:

- deferred open: init then delete INI before first INI-consulting accessor
  gives not found; atomic replacement before first open reads the replacement;
  CLI/env hit never opens an unreadable INI;
- resumable pumping across >4 KiB chunks, CRLF split at chunk boundary,
  duplicate first-wins across chunks, bounds/cap/large-file existing tests;
- getter stop-at-key vs drain contrast: `get(first)` stops before a >4 KiB gap,
  `has(first)` even on the cached key drains, `for_each_ini` drains (even on
  early visitor stop); `has` drain failure returns false with error,
  `for_each_ini` drain failure returns error/value 0 with no visitor;
- stub sticky errors: unreadable error first and later accessor; missing/
  symlink/FIFO absent no error; `ConfigIniStream` allocation failure retry;
  entry-allocation failure sticky including cached getter hit; one-shot
  stamp-query failure via seam covering both (a) open-time acquisition failure
  (`has_stamp` false, sticky file error unchanged, no guard query, cached hit
  follows sticky rule, cleared by re-init/successful write) and (b) guard
  stamp-query failure with baseline `has_stamp` true on cached hit/miss/
  has/for_each (exact error unchanged stored sticky, returned before cached
  hit; next accessor retries guard: query succeeds equal baseline -> cached hit
  returns cached value while miss/has/for_each return sticky; query succeeds
  with new stamp -> reset clears sticky; query fails again -> error again;
  re-init/successful write also clear); destroy-then-init on same Config and
  fresh Config clear sticky errors; cached getter hit returns cached value
  despite sticky failure while getter misses and INI-consulted
  `has`/`for_each_ini` report the sticky error until reset (and a successful
  mismatch reset on a cached key clears cache/sticky and continues as a miss,
  never returning the stale value);
- `set_ini` invalidation: no-stream init -> set_ini -> first lookup reads
  post-write file; failed write untouched (stream/cache/position); complete
  cache stale after write; incomplete cache keeps cached pairs stale and next
  miss sees new value; absence-complete snapshot stays stale after externally
  created file + successful write; sticky error cleared by successful write
  on an incomplete cache with an uncached lookup reopening post-write (writer
  value preserved; complete cache keeps old cached values); post-write in-place
  change undetected while handle closed until re-init; close failure with
  handle still open aborts invalidation with sticky close error/value false/
  stream-cache-position intact and a later successful write retries; close
  failure after handle reset still completes invalidation with close error and
  no `FILE_NOT_OPEN` retry; zero-stream case;
- guard: in-place rewrite refreshes cached key and drops vanished keys;
  >4 KiB file shifted in place parses cleanly from offset 0; atomic replace
  snapshot uses same-size old/new files on every platform (drvfs caveat);
  previously returned value pointer from a getter and key/value pointers
  captured via `fun_config_for_each_ini()` remain readable after reset;
  retirement/replacement allocation failure preserves old cache/handle/stream
  state and retries, including from a getter cache hit or with a sticky failure
  present (returns allocation error, not sticky); external in-place change
  clears a sticky error; exact restart-bound seam sequence: force mismatches so
  one accessor completes initial pass plus 3 allowed resets, then a 4th required
  reset asserts the newly observed stamp is recorded before sticky
  `ERROR_CODE_FILE_IO_FAILED` is set and cache/stream state equals the last
  pass; next accessor with unchanged stamp sees no mismatch (cached getter hit
  returns cached value while miss/has/for_each return sticky); then a genuinely
  new stamp clears sticky via reset, and re-init/successful write also clear;
- destroy: closes handle, frees retired buffers; close failure with handle
  still open keeps `ini_stream`/open handle while freeing maps/retired/path,
  reports error and a subsequent destroy whose close succeeds frees stream;
  close failure after handle reset frees stream/maps/retired/path and reports
  error with no retry.

### D9. Documentation and build-script impact

Update `include/fundamental/config/config.h` prose for the new `Config` field,
lazy loading and first INI-consulting accessor, accessor-time sticky errors
(getter cache hit ignores sticky failure while misses and INI-consulted
`has`/`for_each_ini` report it), getter stop/drain and cached-key `has()` drain,
`set_ini` invalidation/no-stream first lookup/close failure branches based on
`FileHandle.is_open`, guard best-effort behavior and post-write closed-handle
caveat, retired pointer lifetime, destroy close-failure retry/reset branches and
destroy-then-init rule. Update `.opencode/skills/fundamental-config.md` with
the same user-facing behavior.

Build-script impact: **none needed**. No new C source files, public headers,
public symbols or libraries are added. `Config` layout change requires only
recompilation. The new internal header `src/config/configIniPlatform.h` needs
no build-script entry; the portable change-stamp wrapper lives in existing
`arch/config/{linux,windows}-amd64/iniReplace.c`; the arch/file helper lives in
existing `fileHandle.c`. Verified script counts: all 21 scripts that compile
`src/config/config.c` also compile `arch/config/<platform>/iniReplace.c` and
`arch/file/<platform>/fileHandle.c`. 13 scripts compile `env.c` without
`config.c`; the 7 that also compile neither `iniReplace.c` nor `fileHandle.c`
(`demos/batch-renamer`, `demos/console`, `demos/logging`, `demos/trace`,
`tests/freestanding`, `tests/process`, `tests/stackprobe`) gain no new symbol
reference. Test builds already use `FUN_INI_TEST_SEAMS`.

## Risks / Trade-offs

- Same-size in-place rewrite within filesystem timestamp granularity may go
  undetected -> documented best-effort; tests use size-changing rewrites or
  seams. No polling/locking added.
- WSL2 drvfs post-rename `fstat(old_fd)` reports replacement metadata while old
  fd still reads old bytes (spike 01) -> non-native filesystem residual quirk;
  atomic-replace snapshot tests use same-size files so old-handle reads are not
  truncated; native ext4 was not tested.
- Retired allocations accumulate with each detected in-place reload until
  destroy -> bounded per reload by `CONFIG_INI_MAX_BYTES`, documented memory
  note; required to preserve the existing pointer lifetime contract.
- Atomic replacement/delete intentionally keeps the old snapshot; a write
  closes the handle so a later external in-place change is undetected until
  reopen/re-init (old values remain) -> documented in Stale/Invalidation.
- Sticky errors keep an open handle so in-place changes can reset them; an
  accessor always performs the guard check first when a handle is open.
- Close failure during invalidation/destroy is driven by actual handle state
  after close (`stream->handle.is_open`): fail-leaving-open keeps the stream
  and open handle for retry; fail-after-reset completes invalidation or frees
  the stream without retrying `FILE_NOT_OPEN` -> no use-after-free or leaked
  handle; documented retry rules.
- `Config` is a public struct and layout changes -> callers must recompile;
  zero-initialized forged configs remain safe.
- Linux consumer smoke test may retain the pre-existing base limitation
  (`fundamental-cli#13`); this change adds no new source/symbol omissions, so
  record the result honestly if it persists.

## Migration Plan

All code using `Config` must be recompiled against the updated header; there
are no API call-site changes. Re-initialisation must use destroy-then-init on
the same Config or a fresh Config; callers must not call `fun_config_init()`
on a live Config without destroying it. The spec delta uses a supported
`RENAMED Requirements` entry (`Uncapped Eager INI Loading` ->
`Uncapped Lazy INI Loading`) plus `MODIFIED`/`ADDED` blocks; after
implementation archive the change with `openspec archive lazy-ini-loading`,
run the format/build-script checks, full Windows/Linux suites and the
`../fundamental-cli` vendor/smoke verification. Rollback is reverting the
change commit(s) and re-vendoring the previous sources.
