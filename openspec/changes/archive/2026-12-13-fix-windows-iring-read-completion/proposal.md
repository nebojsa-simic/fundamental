# Proposal

## Why

The Windows IoRing strategies - `arch/file/windows-amd64/fileReadRing.c`,
`fileWriteRing.c` and `fileAppend.c` - can report `ASYNC_COMPLETED` without
transferring anything, and they report a genuine short transfer as success. Two
independent defects cause it:

- `PopIoRingCompletion()` returns `S_FALSE` for an empty completion queue, and
  `SUCCEEDED(S_FALSE)` is true, so "no completion yet" is treated as a
  completion. The zero-filled out-parameter then matches request id `0`, because
  each module's `next_*_request_id` starts at `0`.
- The poll functions never compare the completion's `Information` (bytes
  transferred) with the requested count, so a transfer that moves fewer bytes
  than requested completes successfully.

A caller that uses `FILE_MODE_RING_BASED` therefore gets a success status for an
empty or truncated buffer or file. `FILE_MODE_AUTO` selects the ring path too
whenever the supplied adaptive state has crossed the ring threshold, so the
defect is not limited to callers that name the strategy explicitly. Issues #27
(reads) and #28 (writes/appends).

## What Changes

- Accept a completion only when `PopIoRingCompletion()` returns `S_OK` and the
  completion's `UserData` equals the request's id; the completion record is
  zero-initialised before the call. `S_FALSE` means "nothing yet" and keeps the
  operation pending; any other code fails it with a documented file error.
- Start request ids at `1` and skip `0` on wrap, so a zero-filled record can
  never match a live request.
- Treat a successful completion with `Information < the requested byte count` as
  a failure: `ERROR_CODE_FILE_EOF` for reads (matching mmap and Linux IoRing) and
  `ERROR_CODE_FILE_IO_FAILED` for writes and appends, where a partial transfer is
  an I/O failure rather than an end-of-file condition.
- Create the write and append rings with `IORING_VERSION_3`, because version 1/2
  report `IORING_OP_WRITE` as unsupported and `BuildIoRingWriteFile` fails with
  `E_NOTIMPL`. Reads keep version 1.
- Remove the "Windows IoRing read strategy is exempt" clause from the `file`
  specification, add the Windows short-read and at/past-EOF scenarios, and add a
  completion requirement covering reads, writes and appends.
- Add Windows ring tests: `tests/fileRead/test.c` (exact, offset, poll-once,
  short read, at/past EOF, empty, zero-byte, missing) and `tests/fileWrite/test.c`
  (exact, offset, missing directory, poll-once), plus a Windows-only
  `tests/fileAppendRing/` suite for the append strategy.

No public API or header change. The shared-ring completion-routing limitation
(#26) is unchanged by this change and remains owned by #26 / slice 5 of #18.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `file`: the "Reads past the end of a file fail cleanly" requirement loses its
  Windows IoRing exemption; short Windows IoRing reads and reads at or past EOF
  now report `ERROR_CODE_FILE_EOF` instead of completing successfully. A new
  requirement states that `ASYNC_COMPLETED` implies exactly the requested number
  of bytes were transferred for reads, writes and appends, that a poll with no
  completion stays pending, and that a partial ring write/append is
  `ERROR_CODE_FILE_IO_FAILED`; a completion consumed by or left for another
  request remains a known limitation until routing is per request (#26).

## Impact

- Code: `arch/file/windows-amd64/fileReadRing.c`, `fileWriteRing.c` and
  `fileAppend.c` (completion acceptance, request ids, failing-pop handling,
  short-transfer checks). `tests/fileRead/test.c` and `tests/fileWrite/test.c`
  gain ring cases; `tests/fileAppendRing/` is new and Windows-only.
- Behaviour: `fun_read_file_in_memory()`, `fun_write_memory_to_file()` and
  `fun_append_memory_to_file()` with `FILE_MODE_RING_BASED` on Windows now return
  `ASYNC_ERROR` where they previously returned `ASYNC_COMPLETED` for short
  transfers and empty files, and no longer complete before the I/O finishes.
  `FILE_MODE_AUTO` without an adaptive state still selects mmap and is
  unaffected; `FILE_MODE_AUTO` with an adaptive state can select the ring path
  and therefore gains the same fixes.
- Out of scope: per-request completion routing on the shared ring (#26);
  deleting the IoRing strategies (slice 5 of #18).