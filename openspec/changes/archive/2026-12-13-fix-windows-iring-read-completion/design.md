# Design

## Context

See `proposal.md` - Why, and the `file` spec delta for the required behaviour.

The three Windows IoRing strategies share one shape: a `create_ring_*()`
allocates a per-request state, lazily creates a process-wide ring
(`CreateIoRing(IORING_VERSION_1, ...)`), opens the file with
`FILE_FLAG_OVERLAPPED`, builds and submits one IoRing request, and returns
`ASYNC_PENDING`. The matching `poll_ring_*()` pops one completion with
`PopIoRingCompletion()` and, when it matches, closes the handle, frees the state
and returns `ASYNC_COMPLETED`/`ASYNC_ERROR`. Reads use
`BuildIoRingReadFile()`; writes and appends use `BuildIoRingWriteFile()`.

Spikes run on Windows 11 amd64 (scratch programs, not committed) established:

- `PopIoRingCompletion()` on an empty queue returns `S_FALSE` (`0x1`).
  `SUCCEEDED(S_FALSE)` is true. The out-parameter was zero-filled
  (`UserData = 0, ResultCode = 0, Information = 0`) even when the caller
  pre-poisoned it with `0xAA`, although the documentation says `S_FALSE` leaves
  it unmodified. Since each `next_*_request_id` starts at `0`, the first request
  in a process matches that record and completes before its I/O has run.
- A read that returns fewer bytes than requested while starting inside the file
  completes with `S_OK` and `Information < bytes_to_read`. A 16-byte request on a
  4-byte file gives `S_OK, Information = 4` and fills only four bytes; the
  current code ignores `Information` and reports success. Writes and appends use
  the same `Information` field for the transferred byte count.
- A read starting at or past EOF completes with `HRESULT_FROM_WIN32(
  ERROR_HANDLE_EOF)` (`0x80070026`), which `file_error_from_hresult()` already
  maps to `ERROR_CODE_FILE_EOF`. An empty file is the same case by deduction (its
  size is 0, so the read starts at EOF), and the empty-file test below confirms
  it.
- A zero-byte read still produces a real completion: `S_OK, Information = 0`.
  The write and append dispatchers return success for a zero-byte request before
  selecting a strategy, so the ring paths never see one.
- A version-1 or version-2 IoRing does not support `IORING_OP_WRITE` on Windows
  11 (`IsIoRingOpSupported(..., IORING_OP_WRITE)` is false and
  `BuildIoRingWriteFile` returns `E_NOTIMPL`); `IORING_VERSION_3` supports it and
  completes with `Information = bytes written`. The write and append strategies
  therefore create a version-3 ring - without that, this fix would be unreachable
  because the path fails when the request is built.

The shared-ring routing defect (#26) is separate: all in-flight requests of a
strategy poll the same queue, so one request can pop another's completion. This
change does not attempt to route completions; it only stops the pollers from
treating "queue empty" and "short transfer" as success.

## Goals / Non-Goals

**Goals:**

- On Windows, `FILE_MODE_RING_BASED` obeys the same exact-transfer contract as
  the other strategies: a short/empty read is `ERROR_CODE_FILE_EOF`, a short
  write/append is `ERROR_CODE_FILE_IO_FAILED`, and neither is
  `ASYNC_COMPLETED`.
- A poll that has not observed this request's completion returns `ASYNC_PENDING`
  without touching state; a failing completion-queue read fails the operation.
- Preserve the current behaviour and public API outside these paths.

**Non-Goals:**

- Per-request completion routing on the shared ring (#26) - a consumed foreign
  completion still terminates the consuming request, as before.
- Deleting the IoRing strategies (slice 5 of #18).
- Changing the mmap strategies, the `file` public header or any build script.

## Decisions

### 1. Accept a completion only for `hr == S_OK`; report a failed pop

Every `poll_ring_*()` initialises `IORING_CQE cqe = { 0 }` before the call and
branches on the pop result:

- `S_OK`: a completion was produced - process it.
- `S_FALSE`: the queue is empty - return `ASYNC_PENDING` without touching state.
- anything else (failed or an undocumented success code): fail the operation
  with `file_error_from_hresult()` for a failed HRESULT or
  `ERROR_CODE_FILE_IO_FAILED` otherwise, and release the handle and state. Only
  `S_OK` carries a record, so any other code must not be read as one.

Why not `SUCCEEDED(hr)`: `S_FALSE` is a success HRESULT, so `SUCCEEDED(S_FALSE)`
is true and the current code consumes an empty queue as a completion. Why
distinguish a failed pop from an empty one: folding both into pending would make
a broken ring poll forever, and `fun_async_await(..., -1)` would never return.

After a successful pop, only a record whose `UserData` equals
`state->request_id` is processed. A non-matching record follows decision 4.

The record is zero-initialised for two reasons: the documentation says `S_FALSE`
leaves the out-parameter unmodified, and this build zero-fills it anyway; starting
from zero makes the code independent of which behaviour a Windows build has.

A successful `SubmitIoRing()` that reports zero submitted entries is left as
pending, not turned into a setup failure. `BuildIoRingReadFile`/`WriteFile`
already queued the SQE, so tearing the state and handle down could leave a queued
SQE referencing a closed handle and a caller buffer that is about to be freed.
The never-submitted hang is speculative (one queued entry should submit) and
pre-existing; it is recorded under Risks.

Write and append also change their ring version from `IORING_VERSION_1` to
`IORING_VERSION_3`, because version 1/2 report `IORING_OP_WRITE` as unsupported
and `BuildIoRingWriteFile` fails with `E_NOTIMPL`. The read path keeps version 1,
which supports `IORING_OP_READ`.

### 2. Request ids start at `1` and never wrap to `0`

Each module's `next_*_request_id` becomes `1` (still a `uint64_t`, incremented
per request, and reset to `1` when it would wrap). Combined with the
zero-initialised record, an unwritten completion record is all-zero and can never
match a live request, so the failure mode of decision 1 cannot silently return.
The spike's `0xAA` pre-poison also showed this build zero-fills on `S_FALSE`, but
the fix does not depend on that. The counters are not synchronised; the modules
are already poll-driven and single-threaded, and #26 tracks the concurrent-use
limit. Each strategy has its own ring and its own counter, so ids cannot collide
across read/write/append.

### 3. Short transfers are failures, decided from `Information`

For a matching completion, a failing `ResultCode` maps through
`file_error_from_hresult()` (which already yields `FILE_EOF` for
`ERROR_HANDLE_EOF`). For a successful `ResultCode`, the poll compares
`cqe.Information` with the requested byte count and sets the error on
`result->error` in the same poll that saw the completion - it never defers to the
finalise path, which would replace an empty error with
`ERROR_CODE_FILE_IO_FAILED`:

- reads: `Information < bytes_to_read` is `ERROR_RESULT_FILE_EOF` (the file ended
  inside the requested range), matching mmap and Linux IoRing;
- writes and appends: `Information < bytes_to_write/append` is
  `ERROR_CODE_FILE_IO_FAILED` with an "incomplete" message, because a partial
  write is an I/O failure, not an end-of-file condition.

`Information == requested` (including the 0-byte read) stays a success.
`Information > requested` cannot occur for a matching record; a transfer cannot
move more than the requested length, and a larger value would imply a request-id
wrap.

The adaptive EMA update stays keyed to a successful completion, so a failed or
short transfer no longer nudges the strategy.

### 4. Keep the existing foreign-completion behaviour

When a genuine completion arrives whose `UserData` does not match, the poll
records its status in `state->async_status` and returns `ASYNC_PENDING`; the next
poll finalises with that status. That is the pre-existing behaviour #26 describes
("a consumed foreign completion still terminates the consumer"). Changing it here
would silently convert a wrong result into a request that never completes, which
is a #26 decision. This change leaves that branch intact and only prevents the
empty-queue record from entering it. The added completion requirement states the
same limitation in user-facing terms.

### 5. Shared state helpers

Each ring file gets `destroy_ring_*()` (close the handle if valid, free the
state) and `finish_ring_*()` (destroy, then null `result->state` and
`result->poll`). Nulling the result pointers removes the dangling-state window a
caller could otherwise re-poll, and it lets the tests return an inert result.
`create_ring_*()` initialises `state->file_handle = INVALID_HANDLE_VALUE` before
any failure path, so setup cleanup can call the same destroy helper instead of
hand-rolling a close/free pair against an uninitialised handle.

### 6. Tests are Windows-only and use the sibling suites' harnesses

`tests/fileRead/test.c` and `tests/fileWrite/test.c` build only on Windows and
currently use `assert()` with `printf`. Converting them is a separate cleanup, so
the new ring cases follow `tests/fileRead/test_linux.c` instead: each case
reports through a helper that prints `GREEN_CHECK <name>` or `FAIL: <name>`, and
`main()` counts failures and returns non-zero. The append strategy lives in a new
Windows-only suite, `tests/fileAppendRing/`, because the shared
`tests/fileAppend/test.c` is compiled on both platforms and AGENTS.md forbids
platform `#ifdef` in shared test sources. No existing build script needs a new
library source.

Case list:

- reads (`tests/fileRead/test.c`): exact, non-zero offset inside a larger file,
  single direct poll that only counts a completion with the bytes present, short
  read, offset past EOF, offset at EOF on a non-empty file, empty file, zero-byte
  read with an untouched buffer, missing file;
- writes (`tests/fileWrite/test.c`): exact, non-zero offset patch, missing
  directory, single direct poll with the bytes present on the file;
- appends (`tests/fileAppendRing/test.c`): exact, missing directory, zero-byte
  append, single direct poll with the bytes present on the file.

The `printf` + `GREEN_CHECK` output is a deliberate, temporary deviation from the
AGENTS.md console-module convention: it keeps the fileRead/fileWrite scripts free
of a console source, and converting those Windows suites is a separate cleanup.
The new append suite could use the console module, but stays consistent with the
other ring cases. New cases report assertions through the helper; `assert()`
remains only for fixture setup in the existing suites. Awaits in the ring helpers
are bounded (5 s) so a no-progress ring produces a `FAIL:` instead of hanging the
test runner, and the direct-poll guard checks `result.poll == NULL` before
touching it, because a setup error returns a result with no poll function.

A probe runs one exact ring operation first and distinguishes three outcomes:
available, `CreateIoRing failed` (an older Windows build without a usable
IoRing, so the ring cases print `skipped ... (IoRing unavailable)` and the suite
passes, mirroring the Linux suite's `io_uring unavailable` skip), or a probe
fixture failure (reported as a normal test failure). The probe cannot help if the
OS loader cannot resolve `CreateIoRing` at process start - that is a pre-existing
property of linking the ring sources on older Windows, not something this change
introduces.

There is no public-API way to force an empty completion queue: the I/O usually
completes before the first poll (a 16 MiB read did on the spike machine), and
`fun_async_await(..., 0)` would cancel rather than observe a single poll. The
single-direct-poll case is the best available guard: it cannot force the race,
but it fails if the race happens and never false-fails, because a genuinely
completed operation has already written its bytes. The `S_OK`/request-id
guarantee is additionally covered by the spike findings above and by review,
while the deterministic short-read test guards the read `Information` check (a
short write/append needs a full volume and is verified by review). The failed
completion-queue branch (spec scenario "Completion queue cannot be read") needs an
unusable process-global ring handle and is likewise verified by review, not by a
test. A
large-read timing test was rejected: it would add tens of MiB to the suite and
only catch the race on a slow enough machine. The spec's "Poll before the
transfer completes" scenario is the contract that spike, the poll-once cases and
review attest.

### 7. The specification gains the cross-strategy contract

The `file` main spec currently exempts the Windows IoRing read strategy from the
past-EOF requirement "until it is replaced". After this change the exemption is
false, so the delta replaces that requirement with the cross-strategy wording and
adds the Windows scenarios (see `specs/file/spec.md`). A second, added
requirement records the completion contract for reads, writes and appends:
`ASYNC_COMPLETED` implies exactly the requested number of bytes were transferred,
a poll with no observed completion stays pending, a partial ring write/append is
`ERROR_CODE_FILE_IO_FAILED`, and a failed completion-queue read fails the result.
No other capability changes.

## Risks / Trade-offs

- [Shared ring still corrupts results under concurrent ring operations (#26)] →
  unchanged, explicitly out of scope; the polls still consume foreign
  completions. Left to #26 / slice 5.
- [A short transfer may still have written the partial bytes into the caller
  buffer before the error is reported] → the error status is authoritative;
  callers must not use the buffer/file after an error. This matches the Linux
  IoRing behaviour, which also copies partial bytes before failing.
- [Request ids are process-wide and not thread-safe] → the async poll model is
  single-threaded; #26 covers concurrent use. The value only needs to be unique
  among in-flight requests, and a wrap needs 2^64 requests.
- [A timed-out ring operation leaves a stray completion] → the ring polls ignore
  the cancellation marker that `fun_async_await()` sets on timeout, so the
  handle/state leak and the request's completion stays in the process-wide ring.
  A later operation can pop it as a foreign completion and terminate on it (the
  #26 behaviour). This is pre-existing; the mmap poll leaks its state on timeout
  too. A proper cancel path belongs to #26 / the replacement engine.
- [`BuildIoRingReadFile`/`WriteFile` take a `UINT32` byte count while the public
  parameters are `uint64_t`] → pre-existing: a request of 4 GiB or more is
  truncated at the API boundary. Before this change it could silently "succeed";
  after the `Information` check it fails with `FILE_EOF` (read) or
  `FILE_IO_FAILED` (write/append), which is safe but not a precise code. A
  dedicated pre-check is out of scope; the API is slated for deletion in slice 5
  of #18.
- [Windows builds older than 22000 cannot create an IoRing] → the tests skip on
  the `CreateIoRing failed` setup error; the strategies already reported
  `ERROR_CODE_FILE_IO_FAILED`. The loader-level limitation is pre-existing.
- [Write and append now require an `IORING_VERSION_3` ring (Windows 11 22H2+)] →
  version 1/2 reject `IORING_OP_WRITE` with `E_NOTIMPL`, so those strategies never
  worked on older builds either. Explicit ring writes/appends now fail at
  `CreateIoRing` instead of `BuildIoRingWriteFile`, both as
  `ERROR_CODE_FILE_IO_FAILED`, and `FILE_MODE_AUTO` still selects mmap. The ring
  tests skip on the `CreateIoRing failed` message.
- [A successful `SubmitIoRing()` reporting zero submitted entries leaves the
  operation pending forever] → one queued entry should submit, so this is
  speculative, and it is pre-existing. Turning it into a setup failure was
  rejected: the SQE is already queued and tearing down the handle/state could
  leave it referencing freed resources.
- [A failed `PopIoRingCompletion()` frees the state while the submitted
  operation may still be in flight] → a pop failure implies an unusable
  process-global ring handle, which this code never closes; in that already-broken
  state the caller buffer cannot be protected regardless of whether the state is
  freed or leaked. The handlers fail closed rather than polling forever.
  Reachability is speculative; the alternative (retry until timeout) would hang an
  unbounded await.

## Migration Plan

None. No API, header or data-format change. Existing build scripts are
unchanged; one Windows-only suite script is added. Reverting is a local revert
of the three ring files, the ring tests and the spec delta.

## Open Questions

None.