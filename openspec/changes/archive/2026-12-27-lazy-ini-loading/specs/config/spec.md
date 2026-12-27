# Spec Delta

## RENAMED Requirements

- FROM: `### Requirement: Uncapped Eager INI Loading`
- TO: `### Requirement: Uncapped Lazy INI Loading`

## MODIFIED Requirements

### Requirement: Uncapped Lazy INI Loading

The config module SHALL load INI lazily without the former 64 KiB cap
(`CONFIG_INI_MAX_BYTES` remains the parse bound) via the file-handle/stream
APIs, without probing the path with `stat`, without an `lseek` size probe, or
comparing bytes read to a pre-read path size to decide how much to read.
Handle metadata queries are allowed: the guard stamp and
`fun_file_read_at()`'s internal clamp.
`fun_config_init()` SHALL NOT open/read the file; accessors report failures;
absent paths yield zero pairs.

#### Scenario: INI file larger than the previous cap loads fully

- **WHEN** the INI file is larger than 64 KiB but within `CONFIG_INI_MAX_BYTES`
  and an accessor (`fun_config_get_string()` or `fun_config_for_each_ini()`)
  triggers loading
- **THEN** every parseable entry is loaded through the lazy pump
- **AND** no entry is silently dropped for exceeding the former 64 KiB window

#### Scenario: Missing INI file

- **WHEN** the INI file does not exist and a Config is initialized
- **THEN** initialization succeeds
- **AND** an INI lookup reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND` and
  `fun_config_for_each_ini()` succeeds with zero pairs
- **AND** configuration still comes from the CLI and environment sources

#### Scenario: Open or read failure

- **WHEN** the INI file exists but cannot be opened or read, for example because
  of a permission denial or a refused platform I/O ring under seccomp or
  pre-22000 Windows
- **THEN** initialization succeeds without reporting that failure
- **AND** the first accessor that reaches the INI source reports the failure

#### Scenario: Reading uses the handle, not a size probe

- **WHEN** the INI source is lazily loaded through an accessor
- **THEN** the file is read through the file-handle/stream APIs
- **AND** no `stat`/`lseek` size probe or pre-read path size comparison decides
  how much to read
- **AND** the only handle metadata queries are the guard stamp and
  `fun_file_read_at()`'s internal size clamp

### Requirement: Stale In-Memory Snapshot After Write

A successful `fun_config_set_ini()` SHALL NOT change values already reported
from the cache. Cached values stay stale until re-initialisation: an
incomplete stream reopens the post-write file on the next miss, a complete or
absent cache stays complete, and with no stream yet the first lookup reads the
post-write file. Failed writes change nothing. Success closes the handle (see
`INI Stream Invalidation After set_ini`), so later in-place changes are
undetected until reopen/re-init.

#### Scenario: Read still returns the old value

- **WHEN** the INI file has `fundamental = v1` and a getter or drain cached that
  pair before the write
- **AND** a write changes it to `v2`
- **THEN** `fun_config_get_string(config, "fundamental")` still returns `v1`
- **AND** after destroy-and-re-init it returns `v2`

#### Scenario: No-stream write is read on the first lookup

- **WHEN** `fun_config_init()` completes without any INI-consulting accessor
- **AND** `fun_config_set_ini(config, "k", "written")` succeeds
- **THEN** the first INI-consulting lookup reads the post-write file and
  returns `written` with no old cached value

#### Scenario: Other accessors are unaffected

- **WHEN** any key is written successfully while the cache had reached complete
  state (EOF, byte-cap or absence)
- **THEN** immediate reported values from `fun_config_has()`,
  `fun_config_get_int()`, `fun_config_get_bool()` and
  `fun_config_for_each_ini()` for the old snapshot behave as before the write

#### Scenario: Incomplete cache keeps cached pairs stale and reopens the post-write file

- **WHEN** `first = one` precedes a gap larger than a 4 KiB read chunk and
  `second = two` follows it, and a getter for `first` stopped the pump before
  `second`
- **AND** `fun_config_set_ini(config, "second", "changed")` succeeds
- **THEN** `fun_config_get_string(config, "first")` still returns `one`
- **AND** `fun_config_get_string(config, "second")` returns `changed`

#### Scenario: Complete cache stays stale after a write

- **WHEN** the INI file contains `first = one`, a gap larger than 4 KiB, then
  `second = two`, and `fun_config_has()` or `fun_config_for_each_ini()` drained
  it to EOF
- **AND** `fun_config_set_ini(config, "second", "changed")` succeeds
- **THEN** `fun_config_get_string(config, "second")` still returns `two`

#### Scenario: Absence-complete snapshot stays stale after a write

- **WHEN** the first INI-consulting accessor finds the INI path missing, leaving
  a complete absent cache with zero pairs
- **AND** the file is created externally with `present = yes`
- **AND** `fun_config_set_ini(config, "present", "written")` succeeds
- **THEN** `fun_config_get_string(config, "present")` still reports
  `ERROR_CODE_CONFIG_KEY_NOT_FOUND`
- **AND** after destroy-and-re-init it returns `written`

#### Scenario: Post-write in-place change is not detected while handle is closed

- **WHEN** a complete cache was reported before a successful write, so the
  write closed the lazy handle
- **AND** the file is then rewritten externally in place
- **THEN** accessors keep reporting the old cached values without a guard error
- **AND** destroy-and-re-init reads the rewritten file

### Requirement: Config Destroy

`fun_config_destroy()` SHALL close any open lazy INI handle and free config
resources. On close error it SHALL report the error: if `FileHandle.is_open`
remains true it releases non-stream resources (maps, retired buffers, path)
and keeps `Config.ini_stream` with the open handle for retry; if close reset
the handle closed it frees the stream and all resources with no retry. NULL is
a no-op returning success. Re-initialisation means destroy-then-init or a fresh
Config; never init a live Config.

#### Scenario: Destroy valid config

- **WHEN** fun_config_destroy(config) is called with valid config
- **THEN** all internal memory is freed
- **AND** INI file contents are released
- **AND** function returns SUCCESS

#### Scenario: Destroy NULL config

- **WHEN** fun_config_destroy is called with NULL config
- **THEN** the call is a no-op and returns success

#### Scenario: Destroy closes the lazy INI handle

- **WHEN** a lazy lookup opened the INI handle and `fun_config_destroy()` is called
- **THEN** the handle is closed and the lazy stream state is freed
- **AND** the function returns success

#### Scenario: Destroy releases retired INI allocations

- **WHEN** an in-place modification reset retired earlier INI entry buffers
  before `fun_config_destroy()`
- **THEN** every retired buffer is freed
- **AND** the function returns success

#### Scenario: Destroy close failure with handle still open keeps stream for retry

- **WHEN** closing the open lazy INI handle fails during `fun_config_destroy()`
  and `FileHandle.is_open` remains true
- **THEN** the returned result carries the close error
- **AND** maps, retired buffers and the path are still released
- **AND** `Config.ini_stream` remains with the open handle
- **AND** a later `fun_config_destroy()` that closes the handle successfully
  frees the stream state and returns success

#### Scenario: Destroy close failure after handle reset frees everything

- **WHEN** closing the open lazy INI handle fails during `fun_config_destroy()`
  and the close reset the handle (`FileHandle.is_open` false)
- **THEN** the returned result carries the close error
- **AND** maps, retired buffers, path and stream state are freed with
  `Config.ini_stream` NULL
- **AND** a later `fun_config_destroy()` returns success without retrying close
  on a closed handle

## ADDED Requirements

### Requirement: Lazy INI Opening and Incremental Pumping

`fun_config_init()` SHALL capture the INI path and apply portable path limits
without opening or reading the INI file. The first INI-consulting accessor
(lookup or enumeration) that needs the source and misses the cache SHALL lazily
allocate stream state, open the current path and pump the incremental lexer
into the INI map. CLI and environment hits SHALL NOT open or touch the INI
source. Getters SHALL stop pumping as soon as the requested key is stored, at
EOF, at absence or at the byte cap.

#### Scenario: Deferred open after initialization

- **WHEN** the INI file exists at `fun_config_init()` and is deleted before the
  first INI-consulting accessor
- **THEN** initialization succeeds
- **AND** that accessor reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND` without a file
  I/O error

#### Scenario: Atomic replacement before first open reads the replacement

- **WHEN** the INI file exists at `fun_config_init()` and is atomically
  replaced by a file with different content before the first INI-consulting
  accessor
- **THEN** the first lookup returns values from the replacement file

#### Scenario: CLI and environment hits do not touch the INI file

- **WHEN** a command-line or environment value satisfies a lookup
- **AND** the INI file is missing or unreadable after initialization
- **THEN** the lookup returns the CLI or environment value with success
- **AND** no INI open or read failure is reported

#### Scenario: Lazy pumping resumes across 4 KiB chunks

- **WHEN** the INI file has key/value pairs separated by more than 4 KiB of
  comments, including a `\r\n` split at a 4 KiB chunk boundary
- **THEN** lookups for keys in later chunks return the parsed values
- **AND** the results equal a whole-file parse

#### Scenario: Duplicate keys stay first-wins across lazy chunks

- **WHEN** a duplicate key's first occurrence is in an earlier 4 KiB chunk and
  its second occurrence is in a later chunk
- **THEN** lazy pumping stores and returns only the first value

### Requirement: Drain for INI Existence and Enumeration

`fun_config_has()` and `fun_config_for_each_ini()` SHALL drain any INI-consulted
lazy stream to complete (EOF, byte cap or absence) before reporting; a CLI or
environment hit SHALL short-circuit without touching INI. Any `has()` call that
reaches INI, including a cached key, SHALL drain. On drain failure `has()` SHALL
return false with the error; `for_each_ini()` SHALL return the error with value
zero and call no visitor.

#### Scenario: has on a cached key still drains

- **WHEN** `first = one` precedes a gap larger than 4 KiB and `second = two`
  follows it, and a getter for `first` caches `first` without draining
- **AND** `fun_config_has(config, "first")` is called
- **THEN** it returns true and drains the stream to complete
- **AND** `fun_config_set_ini(config, "second", "changed")` followed by
  `fun_config_get_string(config, "second")` still returns `two`

#### Scenario: for_each_ini drains before an early stop

- **WHEN** the INI file contains `first = one`, a gap larger than 4 KiB, then
  `second = two`, and `fun_config_for_each_ini()` walks it with a visitor that
  returns `false` on `first`
- **THEN** the result visits one pair and drained the stream to complete
- **AND** a later write to `second` leaves `fun_config_get_string()`
  returning the old `two` value

#### Scenario: Drain failure visits no pairs

- **WHEN** the lazy INI open or read fails with the unreadable-file fixture
- **AND** `fun_config_for_each_ini()` is called
- **THEN** it returns that error with result value zero
- **AND** the visitor is not invoked

#### Scenario: has drain failure returns false with the error

- **WHEN** the lazy INI open or read fails with the unreadable-file fixture
- **AND** `fun_config_has(config, "first")` is called
- **THEN** it returns value false with that error

### Requirement: Lazy INI Failure Reporting and Stickiness

`fun_config_init()` SHALL NOT report INI open/read failures. Lazy open/read,
stream I/O, stamp, parse, entry-allocation failures stay sticky until re-init,
in-place reset or successful write; getter misses and INI-consulted
`has()`/`for_each_ini()` return them. Getter cache hits return cached values
despite stickiness; guard stamp-query failure with baseline returns first;
mismatch reset is a miss. `ConfigIniStream` and reset-allocation failures retry
(not stored). Absent paths are error-free.

#### Scenario: Unreadable INI fails on the first accessor and stays sticky

- **WHEN** the INI file exists at the captured path but cannot be opened or read,
  for example by permission denial or a refused platform I/O ring
- **THEN** `fun_config_init()` succeeds
- **AND** the first accessor that reaches the INI source returns the file error
- **AND** a later accessor returns the same sticky error

#### Scenario: Missing, symlink and non-regular paths stay absent

- **WHEN** the captured INI path is missing, a symbolic link, a directory or a FIFO
- **THEN** initialization succeeds
- **AND** an INI lookup reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND`
- **AND** `fun_config_has()` returns false with no error
- **AND** `fun_config_for_each_ini()` succeeds with zero pairs

#### Scenario: ConfigIniStream allocation failure is retried

- **WHEN** allocating the lazy `ConfigIniStream` fails on one accessor and
  succeeds on the next
- **THEN** the first accessor returns the allocation error
- **AND** the next accessor succeeds and reads the INI file

#### Scenario: Cached getter hit ignores sticky failure

- **WHEN** `first = one` precedes a gap larger than 4 KiB, `second = two`
  follows it, and a getter for `first` caches `first`
- **AND** a later chunk read fails with a sticky error
- **THEN** `fun_config_get_string(config, "first")` still returns `one`
- **AND** `fun_config_get_string(config, "second")`,
  `fun_config_has(config, "first")` and `fun_config_for_each_ini()` report the
  sticky error until reset, re-init or a successful write

#### Scenario: Open-time stamp acquisition failure is sticky

- **WHEN** the handle's change-stamp query returns a file `ErrorResult` while
  opening the INI source
- **THEN** the encountering accessor returns that exact file error code
  unchanged and stores it sticky with no baseline stamp (`has_stamp` false)
- **AND** no guard stamp query is attempted without a baseline; getter misses
  and INI-consulted `has()`/`for_each_ini()` return the sticky error, while a
  getter INI cache hit follows the sticky cache-hit rule
- **AND** re-initialisation or a successful write clears the sticky error

#### Scenario: Guard stamp-query failure is sticky and suppresses cached hit

- **WHEN** a baseline stamp exists (`has_stamp` true) and the guard check's
  stamp query returns a file `ErrorResult` during a cached getter hit, getter
  miss, `has()` or `for_each_ini()`
- **THEN** that accessor returns the exact file error code unchanged, stores
  it sticky, and does not fall through to the cached hit
- **AND** a later accessor runs the guard check again; with a one-shot query
  failure cleared and the stamp equal to baseline, a cached getter hit returns
  the cached value while misses and `has()`/`for_each_ini()` return the sticky
  error
- **AND** a later stamp query that succeeds with a different stamp triggers an
  in-place reset that clears sticky; re-initialisation or a successful write
  also clears it

#### Scenario: Entry allocation failure is sticky including cached keys

- **WHEN** a getter for `first` has cached `first`, and a later getter miss
  for `second` pumps a pair whose entry allocation fails
- **THEN** that accessor returns the allocation error
- **AND** later getter misses and INI-consulted `has()`/`for_each_ini()` return
  the same sticky error
- **AND** `fun_config_get_string(config, "first")` still returns its cached
  value
- **AND** re-initialisation or a successful write clears the sticky error

#### Scenario: Re-initialisation clears a sticky lazy error

- **WHEN** a lookup has stored a sticky lazy error
- **AND** the Config is destroyed and re-initialised on the same Config (or a
  fresh Config is initialised) after the file becomes readable
- **THEN** the next accessor retries the INI source and succeeds with no old
  sticky error

### Requirement: INI Stream Invalidation After set_ini

On success `fun_config_set_ini()` SHALL close an open lazy handle and clear a
sticky error; complete/absent caches stay complete and return old cached
values; incomplete streams keep cached pairs first-wins and reopen post-write
path next miss. Failed writes leave stream, handle, cache and position
untouched. A close error returns value false: invalidation completes if close
reset the handle, else aborts sticky with state intact for retry. Reported
values: `Stale In-Memory Snapshot After Write`.

#### Scenario: Failed write leaves stream and cache untouched

- **WHEN** a lazy lookup stopped mid-file and `fun_config_set_ini()` fails
  validation or replacement
- **THEN** the stream stays at its previous position and the cache is unchanged
- **AND** a later lookup resumes from that position

#### Scenario: Successful write clears a sticky lazy error

- **WHEN** an incomplete cache (for example a getter stopped mid-file) has a
  stored sticky error and a later `fun_config_set_ini()` succeeds
- **THEN** the write succeeds with the writer's result value preserved
- **AND** an accessor needing an uncached INI key reopens the post-write file
  instead of returning the old sticky error
- **AND** a getter for an already cached key still returns its cached value

#### Scenario: Complete cache clears sticky but keeps old cached values

- **WHEN** a complete cache has a stored sticky error and a later
  `fun_config_set_ini()` succeeds
- **THEN** the write succeeds and clears the sticky error
- **AND** getters return the old complete cached values without re-reading the
  post-write file

#### Scenario: Close failure with handle still open aborts invalidation

- **WHEN** the lazy INI handle is open, the write succeeds, and closing the
  handle fails leaving `FileHandle.is_open` true
- **THEN** the write result carries the close error with value false
- **AND** the stream, handle, cache and position remain intact with the close
  error sticky
- **AND** a later `fun_config_set_ini()` whose close succeeds completes
  invalidation and returns success

#### Scenario: Close failure after handle reset still completes invalidation

- **WHEN** the lazy INI handle is open, the write succeeds, and closing the
  handle fails after resetting the handle (`FileHandle.is_open` false)
- **THEN** the write result carries the close error with value false
- **AND** normal invalidation completes (complete cache stays complete;
  incomplete cache resets to reopen post-write on the next miss) and sticky is
  cleared as on a normal success
- **AND** a later write does not retry close on the already-closed handle

### Requirement: In-Place INI Modification Detection

The lazy INI stream SHALL capture an internal change stamp (open file object's
size, modification time and change time) at open and after each chunk read.
While the handle is open it SHALL compare the stamp before each INI-consulted
lookup and around chunk reads, recording it anew after a clean read or reset.
A mismatch triggers a cache rebuild from byte 0. Atomic replacement, rename or
delete leaves the open snapshot unchanged. Same-size rewrites within timestamp
granularity may go undetected.

#### Scenario: In-place rewrite refreshes cached keys and drops vanished keys

- **WHEN** the INI file has `keep = old` and `gone = present`, a lookup caches
  `keep`, and the file is then rewritten in place with a size change to
  `keep = new` only
- **THEN** `fun_config_get_string(config, "keep")` returns `new`
- **AND** `fun_config_get_string(config, "gone")` reports
  `ERROR_CODE_CONFIG_KEY_NOT_FOUND`

#### Scenario: Large file shifted in place reparses cleanly from zero

- **WHEN** a file larger than 4 KiB has its first chunk cached, and it is then
  rewritten in place with a size change that shifts a later key
- **THEN** the next lookup replays from byte 0 without a mid-line splice
- **AND** returns the shifted key's current value

#### Scenario: Atomic replacement keeps the old snapshot

- **WHEN** the INI path is atomically replaced by a new same-size file object
  while the lazy handle is open
- **THEN** lookups keep reading the old object's snapshot
- **AND** destroy-and-re-init reads the replacement's content

#### Scenario: External in-place change clears a sticky error

- **WHEN** a sticky lazy error is stored while the handle is open and the file
  is then changed in place
- **THEN** the next lookup detects the stamp change, clears the sticky error and
  replays the current content

### Requirement: Bounded In-Place INI Reload

On an in-place change the lazy stream SHALL retire old cache entries, rebuild
the INI map empty, reset lexer/chunk/carry/parsed bytes/file offset/
completion/sticky state, record the new stamp and pump from byte 0.
`CONFIG_INI_GUARD_MAX_RESTARTS` is 3 (initial pass plus up to 3 resets). A 4th
required reset SHALL record the observed stamp before setting sticky
`ERROR_CODE_FILE_IO_FAILED` with last-pass cache/stream state; cached getter
hits keep the sticky rule, misses/has/for_each return it.

#### Scenario: Restart replays from byte 0 without duplicate corruption

- **WHEN** the first key was cached from chunk one, the file is rewritten in
  place so the first key changes and another key moves within the first chunk
- **THEN** the next lookup restarts at offset 0 and returns the updated values
- **AND** no duplicate of the first key prevents the new value from being stored

#### Scenario: Fourth required reset exceeds the restart bound

- **WHEN** stamps change so that one accessor call detects a 4th required
  reload reset after the initial pass and 3 allowed resets
- **THEN** before returning the stream records the newly observed stamp in its
  stamp state and sets sticky `ERROR_CODE_FILE_IO_FAILED`
- **AND** cache/stream state stays as of the last completed pass and the next
  accessor with unchanged stamp sees no mismatch: cached getter hits return
  cached values while misses and INI-consulted `has`/`for_each` return the
  sticky error
- **AND** a later genuinely new stamp change, re-initialisation or successful
  write clears the sticky error and may reset/reload
- **AND** no unbounded retry loop occurs

### Requirement: INI Pointer Lifetime Across Cache Resets

When an in-place modification reset replaces the INI cache, previously stored
key and value buffers SHALL NOT be freed. They SHALL be detached from the map
and retained in a retired-allocation list until `fun_config_destroy()`. The
replacement map and retirement record SHALL be allocated before detaching
anything; on allocation failure the old cache SHALL stay intact and the
accessor SHALL return the allocation error. Each reload retains the previous
snapshot's buffers until destroy.

#### Scenario: Previously returned key and value pointers stay valid after a reset

- **WHEN** an accessor returned a pointer to a cached INI value and
  `fun_config_for_each_ini()` yielded the cached key and value pointers
- **AND** a later in-place change resets the cache
- **THEN** both previously returned key and value pointers still yield the old
  key/value strings until `fun_config_destroy()`
- **AND** the new lookup returns the updated value from the rebuilt cache

#### Scenario: Allocation failure during reset preserves the old cache

- **WHEN** allocating the retirement record or replacement map fails while
  handling an in-place change during a getter cache hit or when a sticky
  failure exists
- **THEN** that accessor returns the allocation error and it is not stored
  sticky
- **AND** the old cache, its pointer, handle and stream stamp/state remain
  intact and usable
- **AND** a later accessor with allocation available retries the guard reset
  before cache-hit/sticky return (the existing sticky failure still applies if
  it remains)
