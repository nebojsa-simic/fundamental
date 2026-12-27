# Proposal: lazy-ini-loading

## Why

`fun_config_init()` currently opens and reads the entire INI file eagerly, so a
missing or unreadable INI source fails startup even when every requested key is
served by the command line or environment, and every process pays for parsing an
INI file it may never consult. This is the remaining slice (slice 7) of the
config file-handle work tracked in issue #18 (slices 0-6 are landed).

## What Changes

- `fun_config_init()` captures and validates the INI path without opening or
  reading the file. The first INI-consulting accessor (lookup or enumeration)
  lazily opens the current path and pumps the existing incremental lexer;
  CLI/environment hits never touch the INI source. An atomic replacement before
  first open is read, while a file deleted/replaced after open keeps its
  snapshot.
- Getters stop pumping as soon as the requested key is stored (or at EOF,
  absence or the byte cap); `fun_config_has()` and `fun_config_for_each_ini()`
  drain to complete, including `has()` on a cached key. Duplicate first-wins,
  entry bounds, `CONFIG_INI_MAX_BYTES` parse bound and lexer parity are
  unchanged; `fun_config_init()` no longer reports INI open/read failures.
- INI open/read failures, stream I/O failures, stamp-query failures, parse
  failures and entry-allocation failures move to the encountering accessor and
  stay sticky until re-initialisation (destroy then init on the same Config, or
  a fresh Config), an in-place modification reset, or a successful write;
  getter misses and INI-consulted `has()`/`for_each_ini()` report the sticky
  failure; getter INI cache hit returns cached value unless a successful guard
  mismatch reset clears cache/sticky and continues as a miss, and a guard
  stamp-query failure with a baseline stamp returns before cache-hit/sticky
  handling. `ConfigIniStream` allocation and reset-allocation failures
  are not stored and are retried; guard reset allocations run before
  cache-hit/sticky returns and leave old state intact for retry. Missing,
  symlink and non-regular paths stay absent with zero pairs.
- A successful `fun_config_set_ini()` closes the lazy handle and clears a sticky
  lazy error. Complete/absent caches keep their old snapshot; an incomplete
  stream keeps cached pairs first-wins and reopens the post-write file on the
  next miss. With no lazy stream yet, the first lookup reads the post-write
  file. Failed writes leave stream, cache and position untouched. On close
  error the result returns that error with value false: if
  `FileHandle.is_open` remains true, invalidation aborts with the error sticky
  and stream/handle/cache/position intact so a later successful write retries
  close; if the close reset the handle closed, normal invalidation completes
  and clears sticky as usual.
- An internal handle change stamp (size, modification time, change time) guards
  against in-place modification of the opened INI file: stamp captured at open
  and after each chunk read, compared before INI-consulted lookups and around
  chunk reads, and recorded anew after a clean read/reset. A mismatch resets
  the cache and replays from byte 0 with at most 3 reload restarts per accessor
  call (`CONFIG_INI_GUARD_MAX_RESTARTS = 3`; a 4th required reset records the
  newly observed stamp before returning sticky `ERROR_CODE_FILE_IO_FAILED`
  with last-pass state). Atomic replacement/rename/delete keeps the old
  snapshot; a post-write in-place change is undetected while the handle is
  closed. Same-size rewrites within timestamp granularity are best-effort; the
  spike is recorded in
  `<workspace-root>/.threads/lazy-ini-loading-20261226-215524/round-00-propose/00-explore-spike-01.md`
  (Windows NTFS and WSL2 Linux passed; WSL2 drvfs post-rename fstat quirk is
  documented as a residual non-native filesystem caveat).
- When the guard resets the cache, old key/value buffers are retired in a list
  until `fun_config_destroy()` instead of being freed, preserving the "valid
  until destroy" pointer lifetime. `fun_config_destroy()` closes the lazy
  handle: if close fails while `FileHandle.is_open` remains true, it releases
  non-stream resources (maps, retired buffers, path), reports the error and
  keeps `Config.ini_stream` with the open handle so a later destroy retries
  close; if close fails after resetting the handle closed, it frees the stream
  and reports the error without retry. NULL is a no-op success. Callers must
  not call `fun_config_init()` on a live Config without destroy; re-init means
  destroy-then-init on it or a fresh Config.
- `Config` gains one opaque pointer field `struct ConfigIniStream *ini_stream;`
  with no new public API, error codes or C source units. Header documentation
  and `.opencode/skills/fundamental-config.md` are updated.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `config`: INI loading becomes lazy with accessor-time sticky errors, drain
  semantics, `set_ini` stream invalidation/close-failure state, an in-place
  modification guard with bounded reloads, retained pointer lifetime across
  resets, and lazy-handle cleanup/retry in destroy.

## Impact

- Public header `include/fundamental/config/config.h`: `Config` layout changes
  (all callers must recompile), comments and contract documentation update; no
  new public functions or `ERROR_CODE_*` constants. No new C source files.
- `src/config/config.c`: eager loader replaced by `ConfigIniStream` lazy open,
  pump, guard, retired-allocation list, invalidation hook and destroy cleanup.
- `arch/file/{linux,windows}-amd64/fileHandle.{h,c}`: internal change-stamp
  helper. New internal header `src/config/configIniPlatform.h` (not under
  `include/`) declares the portable stamp wrapper, implemented in
  `arch/config/{linux,windows}-amd64/iniReplace.c` (already includes the arch
  fileHandle header) - not in `env.c`. All 21 scripts that compile
  `src/config/config.c` also compile `arch/config/<platform>/iniReplace.c` and
  `arch/file/<platform>/fileHandle.c`. 13 scripts compile `env.c` without
  `config.c`; the 7 that also compile neither `iniReplace.c` nor
  `fileHandle.c` (`demos/batch-renamer`, `demos/console`, `demos/logging`,
  `demos/trace`, `tests/freestanding`, `tests/process`, `tests/stackprobe`)
  gain no new symbol reference. Existing build scripts need no source-list
  edits (internal headers need no script entries).
- Tests in `tests/config/test_config.c` plus the existing portable fixture API
  for unreadable/symlink/FIFO cases; atomic-replace snapshot tests use
  same-size files to avoid the WSL2 drvfs fstat quirk; full Windows and Linux
  suites, format and build-script checks.
- Docs/skill: `.opencode/skills/fundamental-config.md`; re-vendor into
  `../fundamental-cli` and run the smoke gates (Linux pre-existing limitation
  recorded if still present).
