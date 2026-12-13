# Proposal

## Why

Each Windows IoRing strategy (`arch/file/windows-amd64/fileReadRing.c`,
`fileWriteRing.c`, `fileAppend.c`) owns one process-wide ring
(`global_read_context`, `global_write_context`, `global_append_context`) shared
by every in-flight request of that kind. A poll calls
`PopIoRingCompletion()` and accepts whatever record comes back: on a record
that belongs to another request it stores that completion's status and
terminates itself with it on a later poll, so the record's real owner is left
pending and its buffer is never filled. With two overlapping
`FILE_MODE_RING_BASED` operations, request B can therefore complete with
request A's status while A stays pending. `FILE_MODE_AUTO` selects the ring
strategy once the adaptive state crosses the ring threshold, so callers that
never name the strategy are exposed too. The archived
`fix-windows-iring-read-completion` change kept the behaviour deliberately and
recorded it as a known limitation; it is still incorrect, and issue #26 tracks
it.

## What Changes

- Route each popped completion to the request that submitted it, using
  `IORING_CQE.UserData` as the request id and a per-request registry on the
  ring context. A request keeps `ASYNC_PENDING` until its own record arrives,
  and every request that reports `ASYNC_COMPLETED` has had its own transfer
  applied to its own buffer/file.
- Serialise access to a shared ring: the registry and `PopIoRingCompletion()`
  are guarded by a lock, and build/submit/register happen as one step so a
  completion can never be popped before its request is registered.
- Discard a completion whose owner is no longer registered (cancelled or never
  registered) instead of delivering it to a live request.
- Mark a ring request cancelled when `fun_async_await()` cancels it at its
  deadline, clear the result's `state`/`poll` so the caller cannot touch it
  again, and release the state and file handle from the next completion drain
  that observes the cancelled transfer's record. Freed state is therefore never
  reachable from the registry, and no handle is closed while its transfer may
  still be in flight.
- Extend the `async-await` specification so a poll that cannot release its
  resource without racing an in-flight transfer may defer that release to the
  next completion drain, released exactly once, with the result no longer
  exposing the deferred state.
- Remove the "known limitation" clauses from the `file` specification and state
  the routing guarantee, with Windows ring scenarios for overlapping
  read/write/append operations.
- Add Windows ring regression tests: overlapping reads where an unpolled EOF
  record is queued first (with the named-strategy and `FILE_MODE_AUTO`
  variants), overlapping writes and appends, a named-pipe case for the cancellation path, a\n  `SubmitIoRing` fault-injection case for the submit-failure path, a\n  `PopIoRingCompletion` fault-injection case for the slot-filled cancellation, a white-box registry test for the reap contract, and a
  two-thread case for the ring lock.

The IoRing strategies stay in the library: this change does not remove
`FILE_MODE_RING_BASED`, `FileAdaptiveState` or any `arch/file/windows-amd64`
file.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `file`: "Reads past the end of a file fail cleanly" and "File completion
  implies the requested bytes were transferred" lose their
  consumed/stray-completion limitation clauses; a new requirement states that a
  Windows IoRing completion is delivered to the request that submitted it, that
  a request stays pending until its own completion arrives, and that a
  completion whose request is no longer registered is discarded.
- `async-await`: "Await timeout cancels the pending operation" gains a deferral
  clause, and a new requirement states the deferral itself: the cancellation
  poll may defer a release that would race an in-flight transfer, the result
  stops exposing the deferred state immediately, and the release happens exactly
  once (by the cancellation poll when the transfer already completed, otherwise
  by the next completion drain).

## Impact

- Code: a new `arch/file/windows-amd64/ring_shared.h` (per-request registry,
  lock, registration and polling helpers) and the three ring strategies that
  include it. No public type or function signature changes; `file.h` gains a
  comment stating the buffer and target-handle lifetime for a ring operation
  that is cancelled or whose submit fails.
- Behaviour: overlapping `FILE_MODE_RING_BASED` reads, writes and appends on
  Windows now each complete with their own result instead of one request
  terminating on another request's completion. A ring operation cancelled at
  its await deadline keeps its state until the ring has drained the cancelled
  transfer's completion, then releases it; the transfer may still write into
  the caller's buffer until that point, as it does today.
- Tests: `tests/fileRead/test.c`, `tests/fileWrite/test.c` and
  `tests/fileAppendRing/test.c` gain overlapping-operation cases; the suites
  remain Windows-only where they already are.
- Out of scope: the Linux and Windows mmap/standard strategies, the public file
  API, and any change to the ring strategies' lifetime or availability.