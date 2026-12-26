# File Module Specification

## Purpose
File module provides asynchronous file I/O operations with support for different access patterns, file locking, and change notifications using platform-specific mechanisms.

## Requirements

### Requirement: Asynchronous File Read Operations
The file module SHALL provide function to read file contents asynchronously.

#### Scenario: Read file with parameters  
- **WHEN** fun_read_file_in_memory(Read parameters) is called with valid parameters  
- **THEN** AsyncResult with ASYNC_PENDING status is returned initially
- **AND** .file_path specifies source file to read
- **AND** .output buffer contains pre-allocated memory of sufficient size
- **AND** .bytes_to_read indicates exact quantity to read
- **AND** .offset specifies start position (default 0)  
- **AND** .mode selects access method (FILE_MODE_STANDARD, FILE_MODE_MMAP, etc.)

#### Scenario: Handle read error conditions
- **WHEN** fun_read_file_in_memory encounters inaccessible file or buffer too small
- **THEN** AsyncResult returns with ASYNC_ERROR status
- **AND** proper error code is populated in result.error field

### Requirement: Asynchronous File Write Operations
The file module SHALL provide function to write data to files asynchronously.

#### Scenario: Write data to file
- **WHEN** fun_write_memory_to_file(Write parameters) is called with valid parameters
- **THEN** AsyncResult with ASYNC_PENDING status is returned
- **AND** data in .input buffer is written to .file_path
- **AND** .bytes_to_write bytes are written at specified .offset
- **AND** operation follows specified .mode (storage access strategy)

### Requirement: File Append Operations
The file module SHALL provide function to append data to existing files.

#### Scenario: Append data to file  
- **WHEN** fun_append_memory_to_file(Append parameters) is called
- **THEN** data in .input buffer is appended to .file_path
- **AND** .bytes_to_append bytes are added to end of file
- **AND** uses specified .mode for access pattern

### Requirement: File Locking Operations
The file module SHALL provide thread/process-safe file locking mechanisms.

#### Scenario: Acquire file lock
- **WHEN** fun_lock_file(file_path, out_lock_handle) is called
- **THEN** exclusive lock is acquired on the file
- **AND** FileLockHandle is populated for future unlocking operation
- **IF** unable to acquire lock
- **THEN** appropriate ErrorResult is returned

#### Scenario: Release file lock  
- **WHEN** fun_unlock_file(lock_handle) is called with valid handle
- **THEN** exclusive lock is released
- **AND** other processes can now access the file

### Requirement: File Change Notification System

The file module SHALL provide file change monitoring using platform APIs.
Platform setup failures during registration SHALL report documented file error
codes: a missing parent directory reports `ERROR_CODE_FILE_NOT_FOUND`,
unclassified setup failures default to `ERROR_CODE_FILE_IO_FAILED`, and a path
of 512 bytes or more reports `ERROR_CODE_PATH_TOO_LONG` without overflowing the
path buffer or touching the OS. Memory-allocation and null-argument failures
are outside this requirement.

#### Scenario: Register for file change notifications

- **WHEN** fun_register_file_change_notification(path, callback) is called
- **THEN** system subscribes to platform file monitoring (inotify, FSEvents, etc.)
- **AND** callback function is invoked when changes are detected on the file
- **AND** AsyncResult indicates completion or error status

#### Scenario: Unregister file notification

- **WHEN** fun_unregister_file_change_notification(path) is called
- **THEN** file change monitoring is cancelled for specified path
- **AND** no further callbacks are delivered for that file

#### Scenario: Missing parent directory

- **WHEN** `fun_register_file_change_notification` is called for a path whose
  parent directory does not exist
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_FOUND`

#### Scenario: Over-long notification path

- **WHEN** `fun_register_file_change_notification` is called with a UTF-8 path
  of 512 bytes or more
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_PATH_TOO_LONG`
- **AND** no buffer overflow occurs and no platform monitoring setup is started

#### Scenario: Unclassified setup failure

- **WHEN** platform setup during registration fails for a reason with no more
  specific file code
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_IO_FAILED`
- **AND** `.message` names the failing operation

### Requirement: Reads past the end of a file fail cleanly

`fun_read_file_in_memory` SHALL complete with `ASYNC_ERROR` and `ERROR_CODE_FILE_EOF` when `offset` plus `bytes_to_read` exceeds the file size, with `bytes_to_read` greater than `0`, on all strategies. The mmap strategy SHALL NOT map or copy beyond the file size observed when the read starts, because touching such a page raises a bus error (Linux) or an in-page exception (Windows).

#### Scenario: Buffer larger than the file

- **WHEN** `fun_read_file_in_memory` is called for a file with fewer bytes than `bytes_to_read`
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the process SHALL NOT crash
- **AND** the error code SHALL be `ERROR_CODE_FILE_EOF`

#### Scenario: Offset beyond the end of the file

- **WHEN** `offset` is greater than the file size and `bytes_to_read` is greater than `0`
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the error code SHALL be `ERROR_CODE_FILE_EOF`

#### Scenario: Short read on the Linux IoRing strategy

- **WHEN** `fun_read_file_in_memory` is called with `FILE_MODE_RING_BASED` for a
  file with fewer bytes than `bytes_to_read`
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the error code SHALL be `ERROR_CODE_FILE_EOF`

#### Scenario: Short read on the Windows IoRing strategy

- **WHEN** `fun_read_file_in_memory` is called with `FILE_MODE_RING_BASED` on
  Windows for a file with fewer bytes than `bytes_to_read`, with the requested
  range starting within the file
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the error code SHALL be `ERROR_CODE_FILE_EOF`

#### Scenario: Read starting at or past the end of the file on the Windows IoRing strategy

- **WHEN** `fun_read_file_in_memory` is called with `FILE_MODE_RING_BASED` on
  Windows with `offset` equal to or greater than the file size and
  `bytes_to_read` greater than `0`
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the error code SHALL be `ERROR_CODE_FILE_EOF`

#### Scenario: Exact read still succeeds

- **WHEN** `offset == 0` and `bytes_to_read == file size`
- **THEN** the read SHALL succeed and copy exactly those bytes

### Requirement: Discriminated File Failure Codes

File read, write, append and lock operations SHALL report the cause of a
failure with a documented library code, so callers can distinguish a missing
target, a non-regular target, a permission problem and an unclassified I/O
failure without parsing a message.

#### Scenario: Read a missing file

- **WHEN** `fun_read_file_in_memory` is called for a path that does not exist
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_FOUND`

#### Scenario: Read a directory

- **WHEN** `fun_read_file_in_memory` is called for a directory
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_REGULAR`

#### Scenario: Write or append into a missing directory

- **WHEN** `fun_write_memory_to_file` or `fun_append_memory_to_file` targets a
  path whose parent directory does not exist
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_FOUND`

#### Scenario: Write or append to a directory

- **WHEN** `fun_write_memory_to_file` or `fun_append_memory_to_file` targets a
  directory
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_REGULAR`

#### Scenario: Read a file without read permission

- **WHEN** the operating system denies read access to an existing regular file
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_PERMISSION_DENIED`

#### Scenario: Lock a missing file

- **WHEN** `fun_lock_file` or `fun_file_lock_with_timeout` is called for a path
  that does not exist
- **THEN** the returned `ErrorResult.code` is `ERROR_CODE_FILE_NOT_FOUND`

#### Scenario: Lock contention exceeds the timeout

- **WHEN** an exclusive lock cannot be acquired before the timeout elapses
- **THEN** the returned `ErrorResult.code` is `ERROR_CODE_LOCK_TIMEOUT`

#### Scenario: Unclassified I/O failure

- **WHEN** a file operation fails for a reason with no more specific code
  (for example address-space exhaustion or a failed mapping)
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_IO_FAILED`

### Requirement: File completion implies the requested bytes were transferred

`fun_read_file_in_memory`, `fun_write_memory_to_file` and `fun_append_memory_to_file` SHALL report `ASYNC_COMPLETED` only after exactly the requested number of bytes have been transferred. A poll that has not observed this request's transfer SHALL leave the result `ASYNC_PENDING`, unless the operation was cancelled, and a poll that cannot read the completion queue SHALL fail the result instead.

#### Scenario: Poll before the transfer completes

- **WHEN** the result of a read, write or append is polled before the
  underlying transfer has completed
- **THEN** the result SHALL remain `ASYNC_PENDING`

#### Scenario: Short ring write or append

- **WHEN** a `FILE_MODE_RING_BASED` write or append completes successfully but
  transfers fewer bytes than requested
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the error code SHALL be `ERROR_CODE_FILE_IO_FAILED`

#### Scenario: Completion queue cannot be read

- **WHEN** reading the completion queue of a ring-based operation fails
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the error code SHALL be a documented file error
  (`ERROR_CODE_FILE_IO_FAILED` when no more specific code applies)

### Requirement: IoRing completions are delivered to the request that submitted them

On Windows, a ring-based file operation SHALL receive the completion record of the transfer it submitted, whether `FILE_MODE_RING_BASED` was named or selected by `FILE_MODE_AUTO`. An operation SHALL remain `ASYNC_PENDING` until its own record arrives, unless it is cancelled or its completion queue cannot be read, and its result SHALL reflect its own record only. A record whose request is no longer registered SHALL be discarded without completing any other operation.

#### Scenario: Overlapping ring reads

- **WHEN** two or more ring-based reads are in flight at the same time on Windows and are polled in an order unrelated to the order their completions were queued
- **THEN** each result SHALL report the status and error of its own transfer
- **AND** a read that must fail with `ERROR_CODE_FILE_EOF` SHALL report that error even when another read's completion arrived first
- **AND** each buffer SHALL hold the data of the file that request targeted

#### Scenario: Foreign completion is not applied to the polling request

- **WHEN** a completion is queued for a request that has not been polled, and a different request is polled first
- **THEN** the polling request's result SHALL NOT report the queued record's status or error
- **AND** the queued record SHALL be delivered when its own request is polled

#### Scenario: Ring strategy selected by the adaptive mode

- **WHEN** `FILE_MODE_AUTO` selects the ring strategy because the adaptive state has crossed the ring threshold, and another ring operation is in flight
- **THEN** the operation's result SHALL report its own transfer's status
- **AND** its buffer or target file SHALL receive only its own data

#### Scenario: Overlapping ring writes and appends

- **WHEN** two or more ring-based writes or appends are in flight at the same time on Windows
- **THEN** each operation SHALL complete with its own result
- **AND** each target file SHALL receive the data of the request that named it

#### Scenario: Completion for a cancelled request

- **WHEN** a ring operation is cancelled at its await deadline, and its completion arrives afterwards
- **THEN** that completion SHALL be discarded
- **AND** no other ring operation SHALL complete with it

#### Scenario: Ring submit failure

- **WHEN** a ring operation's submit fails after its request was built
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the request's state and target handle SHALL stay allocated until a drain observes the built entry's completion, or for the process lifetime when that entry is never flushed

### Requirement: Caller-owned file handles open with an explicit access policy

The file module SHALL let a caller open a file once into a caller-owned
`FileHandle` and use it for later operations. The flags select the access
direction (`READ`, `WRITE`), the target policy (`FOLLOW_LINKS`,
`REQUIRE_EXISTING`) and the write shape (`APPEND`, `TRUNCATE`). `APPEND` and
`TRUNCATE` require `WRITE`; the `FileMode` is stored on the handle. The caller
MUST pass a zero-initialised handle, MUST NOT move it while an operation is
pending, and an already-open handle SHALL be refused.

#### Scenario: Read handle

- **WHEN** `fun_file_open` is called with `FUN_FILE_READ` on an existing regular
  file
- **THEN** the result SHALL be `ASYNC_COMPLETED` with no error
- **AND** the handle SHALL serve `fun_file_read_at`, `fun_file_size_of` and
  `fun_file_read_whole`

#### Scenario: Read open never creates the target

- **WHEN** `fun_file_open` is called with `FUN_FILE_READ` for a path that does
  not exist
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_FOUND`
- **AND** no file SHALL be created

#### Scenario: Write handle creates a missing target

- **WHEN** `fun_file_open` is called with `FUN_FILE_WRITE` on a path that does
  not exist and without `FUN_FILE_REQUIRE_EXISTING`
- **THEN** the target SHALL be created and the result SHALL complete without
  error

#### Scenario: Missing target with REQUIRE_EXISTING

- **WHEN** `fun_file_open` is called with `FUN_FILE_REQUIRE_EXISTING` on a path
  that does not exist
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_FOUND`
- **AND** the handle SHALL remain closed

#### Scenario: TRUNCATE empties the target on open

- **WHEN** `fun_file_open` is called with `FUN_FILE_WRITE | FUN_FILE_TRUNCATE`
  on a regular file that already holds data
- **THEN** the target SHALL be empty when the open completes

#### Scenario: TRUNCATE creates a missing target when creation is allowed

- **WHEN** `fun_file_open` is called with `FUN_FILE_WRITE | FUN_FILE_TRUNCATE`
  on a path that does not exist and without `FUN_FILE_REQUIRE_EXISTING`
- **THEN** the target SHALL be created and left empty

#### Scenario: TRUNCATE with REQUIRE_EXISTING on a missing target

- **WHEN** `fun_file_open` is called with
  `FUN_FILE_WRITE | FUN_FILE_TRUNCATE | FUN_FILE_REQUIRE_EXISTING` on a path
  that does not exist
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_FOUND`

#### Scenario: Invalid flag combination

- **WHEN** the flags name `FUN_FILE_APPEND` or `FUN_FILE_TRUNCATE` without
  `FUN_FILE_WRITE`, name neither `FUN_FILE_READ` nor `FUN_FILE_WRITE`, or the
  handle is already open
- **THEN** the result SHALL be `ASYNC_ERROR` with
  `ERROR_CODE_FILE_INVALID_ARGUMENT`

### Requirement: Open refuses links and non-regular targets by default

`fun_file_open` SHALL refuse a symbolic link and a non-regular target unless
`FUN_FILE_FOLLOW_LINKS` is requested. `FUN_FILE_FOLLOW_LINKS` SHALL resolve a
link and SHALL also accept a non-regular target the platform can open, because
the one-shot functions keep their current ability to read one. A FIFO SHALL NOT
block the open in either case.

#### Scenario: Link and non-regular refusal by default

- **WHEN** `fun_file_open` is called without `FUN_FILE_FOLLOW_LINKS` on a
  symbolic link or a non-regular target
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the error code SHALL be `ERROR_CODE_PATH_INVALID` for a refused
  symbolic link and `ERROR_CODE_FILE_NOT_REGULAR` for a refused FIFO, device or
  directory
- **AND** the handle SHALL remain closed

#### Scenario: Refused open does not modify the target

- **WHEN** an open that also requests `FUN_FILE_TRUNCATE` is refused because the
  target is a symbolic link or a non-regular file
- **THEN** the target SHALL NOT be truncated or otherwise modified

#### Scenario: Link acceptance with FOLLOW_LINKS

- **WHEN** `fun_file_open` is called with `FUN_FILE_FOLLOW_LINKS` on a symbolic
  link
- **THEN** the open SHALL resolve the link and use the target

#### Scenario: FIFO open never blocks

- **WHEN** `fun_file_open` is called for a FIFO with no peer, with or without
  `FUN_FILE_FOLLOW_LINKS`
- **THEN** the open SHALL return without waiting for a writer or reader

#### Scenario: Open failure codes

- **WHEN** `fun_file_open` targets a path that does not exist or a path whose
  access is denied
- **THEN** the error code SHALL be `ERROR_CODE_FILE_NOT_FOUND` or
  `ERROR_CODE_PERMISSION_DENIED` respectively

### Requirement: A handle reports the size of the open file

`fun_file_size_of(FileHandle *h, uint64_t *size)` SHALL report the size of the
file the handle refers to, obtained from the open handle rather than from a path
lookup. On error `*size` SHALL be left untouched.

#### Scenario: Size of an open regular file

- **WHEN** `fun_file_size_of` is called on a handle opened for a regular file of
  known length
- **THEN** the result SHALL complete without error and report that length

#### Scenario: Size of a target without a length

- **WHEN** the handle refers to a target the platform cannot size, such as a
  named pipe
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_REGULAR`

#### Scenario: Size of a closed handle

- **WHEN** `fun_file_size_of` is called after `fun_file_close`
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_OPEN`

### Requirement: Positioned reads report the delivered byte count

`fun_file_read_at(FileHandle *h, uint64_t offset, void *dest, size_t capacity,
size_t *got)` SHALL fill up to `capacity` bytes from `offset` and report the
delivered count through `got`. When the handle knows the target's size the read
is clamped to the remaining bytes; otherwise `capacity` is requested. `*got` is
meaningful only when the result is terminal, and is left untouched on error. The
null, closed-handle and read-direction checks run before the zero-capacity
short-circuit.

#### Scenario: Read inside the file

- **WHEN** `capacity` bytes are available from `offset`
- **THEN** the result SHALL complete without error
- **AND** `*got` SHALL equal `capacity`
- **AND** `dest` SHALL hold those bytes

#### Scenario: Read crossing the end of the file

- **WHEN** fewer than `capacity` bytes are available from `offset`
- **THEN** the result SHALL complete without error
- **AND** `*got` SHALL be the number of bytes available
- **AND** those bytes SHALL be copied to `dest`

#### Scenario: Read at or past the end of the file

- **WHEN** `offset` is equal to or greater than the file size
- **THEN** the result SHALL complete without error with `*got == 0`
- **AND** `dest` SHALL NOT be written

#### Scenario: Zero-capacity read

- **WHEN** `capacity` is `0` on an open handle
- **THEN** the result SHALL complete without error with `*got == 0`
- **AND** the handle SHALL NOT be accessed

#### Scenario: Zero-capacity read on an unusable handle

- **WHEN** `capacity` is `0` and the handle is null, closed, or opened with only
  `FUN_FILE_WRITE`
- **THEN** the result SHALL report the applicable misuse error, not a successful
  zero-byte read

#### Scenario: Target without a resolvable length

- **WHEN** the handle refers to a target the platform cannot size, it is read
  with a strategy that can serve that target, and the read transfers fewer than
  `capacity` bytes
- **THEN** the result SHALL complete without error
- **AND** `*got` SHALL be the number of bytes transferred

#### Scenario: Ranged reads on one handle do not interfere

- **WHEN** two positioned reads at different offsets are issued on the same
  handle, from different threads or one after the other
- **THEN** each read SHALL deliver the bytes at its own offset

### Requirement: Positioned writes extend the file and append handles take their offset from the end

`fun_file_write_at(FileHandle *h, uint64_t offset, const void *src, size_t
length)` SHALL write `length` bytes at `offset`, extending the file when the
write reaches past its current end. `ASYNC_COMPLETED` SHALL mean exactly
`length` bytes were written; a shorter ring completion SHALL be
`ERROR_CODE_FILE_IO_FAILED`. On a handle opened with `FUN_FILE_APPEND` `offset`
MUST be `0`, and the data SHALL be written at the end of the file as observed
when the write starts.

#### Scenario: Overwrite inside the file

- **WHEN** a write fits entirely inside the existing file
- **THEN** those bytes SHALL be replaced
- **AND** the file size SHALL NOT change

#### Scenario: Zero-length write

- **WHEN** `length` is `0` on an open writable handle
- **THEN** the result SHALL complete without error
- **AND** the file SHALL NOT be modified

#### Scenario: Write past the end

- **WHEN** `offset + length` is greater than the current file size
- **THEN** the file SHALL be extended to `offset + length`
- **AND** the bytes at `offset` SHALL be the written data

#### Scenario: Append at the end of the file

- **WHEN** `fun_file_write_at` is called with `offset == 0` on an append handle
- **THEN** the data SHALL be written at the current end of the file

#### Scenario: Non-zero offset on an append handle

- **WHEN** `fun_file_write_at` is called with a non-zero `offset` on an append
  handle
- **THEN** the result SHALL be `ASYNC_ERROR` with
  `ERROR_CODE_FILE_INVALID_ARGUMENT`
- **AND** the file SHALL NOT be modified

#### Scenario: Write on a handle without write access

- **WHEN** `fun_file_write_at` is called on a handle opened with only
  `FUN_FILE_READ`
- **THEN** the result SHALL be `ASYNC_ERROR` with
  `ERROR_CODE_FILE_INVALID_ARGUMENT`

#### Scenario: Read on a handle without read access

- **WHEN** `fun_file_read_at` or `fun_file_read_whole` is called on a handle
  opened with only `FUN_FILE_WRITE`
- **THEN** the result SHALL be `ASYNC_ERROR` with
  `ERROR_CODE_FILE_INVALID_ARGUMENT`

#### Scenario: Write to a target the strategy cannot serve

- **WHEN** a write is attempted through a handle opened with
  `FUN_FILE_FOLLOW_LINKS` for a target the selected strategy cannot write, such
  as a named pipe
- **THEN** the result SHALL be `ASYNC_ERROR` with
  `ERROR_CODE_FILE_IO_FAILED`

### Requirement: A handle reads a whole file into a caller buffer

`fun_file_read_whole(FileHandle *h, Memory dest, size_t *total)` SHALL read the
file from offset `0` to its end into `dest` and report the number of bytes read.
When the file is longer than the capacity the memory allocator reports for
`dest`, it SHALL fail with `ERROR_CODE_BUFFER_TOO_SMALL` and SHALL NOT copy a
partial prefix. On error `*total` SHALL be left untouched.

#### Scenario: Whole file fits

- **WHEN** `dest` can hold the whole file
- **THEN** the result SHALL complete without error
- **AND** `*total` SHALL equal the file size
- **AND** `dest` SHALL hold the file contents

#### Scenario: Empty file

- **WHEN** the file is empty
- **THEN** the result SHALL complete without error with `*total == 0`

#### Scenario: Buffer too small

- **WHEN** `dest` is smaller than the file
- **THEN** the result SHALL be `ASYNC_ERROR` with
  `ERROR_CODE_BUFFER_TOO_SMALL`

### Requirement: Durability is requested explicitly on a handle

`fun_file_flush(FileHandle *h, FileDurabilityMode mode)` SHALL apply the
requested durability to the handle. `FILE_DURABILITY_ASYNC` SHALL do nothing and
complete; `FILE_DURABILITY_SYNC` and `FILE_DURABILITY_FULL` SHALL not complete
until the platform has been asked to write the file's buffered data to storage.

#### Scenario: Asynchronous write does not flush

- **WHEN** `fun_file_flush` is called with `FILE_DURABILITY_ASYNC`
- **THEN** the result SHALL complete without error
- **AND** no flush request SHALL be issued

#### Scenario: Synchronous flush

- **WHEN** `fun_file_flush` is called with `FILE_DURABILITY_SYNC` or
  `FILE_DURABILITY_FULL` on a writable handle
- **THEN** the result SHALL complete without error only after the platform
  flush succeeds
- **AND** a failed platform flush SHALL be reported as `ASYNC_ERROR` with
  `ERROR_CODE_FILE_IO_FAILED`

#### Scenario: Flush without write access

- **WHEN** `fun_file_flush` is called with a synchronous mode on a handle opened
  with only `FUN_FILE_READ`
- **THEN** the result SHALL be `ASYNC_ERROR` with
  `ERROR_CODE_FILE_INVALID_ARGUMENT`

### Requirement: Closing a handle releases it and settles outstanding work

`fun_file_close(FileHandle *h)` SHALL release the platform handle and leave the
`FileHandle` closed. It SHALL first drain completion records for work still
registered against that handle. When a cancelled transfer still references the
handle after that drain, the close SHALL fail with
`ERROR_CODE_FILE_IO_FAILED` instead of releasing a handle the system may still be
using; the handle stays open and a later close, after a ring operation drains
the record, SHALL succeed.

#### Scenario: Close an open handle

- **WHEN** `fun_file_close` is called once on an open handle
- **THEN** the result SHALL complete without error
- **AND** later operations on the handle SHALL fail with
  `ERROR_CODE_FILE_NOT_OPEN`

#### Scenario: Close twice

- **WHEN** `fun_file_close` is called on an already-closed handle
- **THEN** the result SHALL be `ASYNC_ERROR` with
  `ERROR_CODE_FILE_NOT_OPEN`

#### Scenario: Close with a cancelled transfer still registered

- **WHEN** a ring operation on the handle was cancelled and its completion has
  not been drained
- **THEN** `fun_file_close` SHALL drain the registered work first
- **AND** if work still references the handle it SHALL return `ASYNC_ERROR` with
  `ERROR_CODE_FILE_IO_FAILED` and leave the handle open
- **AND** a later ring operation of the same kind, followed by a retried close,
  SHALL then succeed

### Requirement: Opens no longer hold exclusive sharing

On Windows, an open handle SHALL NOT prevent another process or a rename from
writing the same file; exclusion SHALL remain the job of `fun_lock_file`.

#### Scenario: Another writer opens the file while a handle is open

- **WHEN** a `FileHandle` is open for reading or writing on Windows
- **THEN** a second process SHALL be able to open the same path for writing
- **AND** an atomic replace of that path SHALL succeed

### Requirement: Handle concurrency

Positioned reads and writes on one handle SHALL be safe to issue concurrently.
Adaptive bookkeeping SHALL NOT corrupt a transfer when two operations update it
at once; its history MAY be best-effort under that concurrency. `fun_file_close`
MUST NOT be called while an operation on the handle is still pending.

#### Scenario: Concurrent positioned reads

- **WHEN** two threads issue `fun_file_read_at` at different offsets on one
  handle
- **THEN** each SHALL deliver the bytes at its own offset
- **AND** neither result SHALL report an error caused by the other

#### Scenario: Concurrent adaptive updates

- **WHEN** two `FILE_MODE_AUTO` operations complete on one handle at the same
  time
- **THEN** neither operation's data SHALL be affected by the state update
- **AND** the stored history SHALL remain a valid adaptive state

### Requirement: Handle misuse is reported with dedicated codes

Operations that receive a closed handle SHALL report `ERROR_CODE_FILE_NOT_OPEN`.
Operations that receive a null handle, buffer or out-parameter SHALL report
`ERROR_CODE_NULL_POINTER`. A request the open handle cannot serve SHALL report
`ERROR_CODE_FILE_INVALID_ARGUMENT` instead of a generic I/O failure.

#### Scenario: Operation on a closed handle

- **WHEN** `fun_file_read_at`, `fun_file_write_at`, `fun_file_read_whole` or
  `fun_file_flush` is called on a closed handle
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_OPEN`

#### Scenario: Null arguments

- **WHEN** a handle operation is called with a null handle, a null buffer or a
  null out-parameter
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_NULL_POINTER`

#### Scenario: Unusable request

- **WHEN** a handle operation requests something the handle cannot serve, such
  as a positioned write through a read-only handle
- **THEN** the result SHALL be `ASYNC_ERROR` with
  `ERROR_CODE_FILE_INVALID_ARGUMENT`

### Requirement: One-shot functions remain wrappers over the handle API

`fun_read_file_in_memory`, `fun_write_memory_to_file` and
`fun_append_memory_to_file` SHALL keep their signatures, parameter structs and
error codes while being implemented over the handle API. Their I/O behaviour
SHALL be unchanged apart from the alignments this change records. A non-null
`.adaptive` pointer SHALL carry state between calls, and the wrappers SHALL
follow symbolic links.

#### Scenario: Exact read through the one-shot function

- **WHEN** `fun_read_file_in_memory` requests more bytes than the file holds
- **THEN** the result SHALL be `ASYNC_ERROR` with `ERROR_CODE_FILE_EOF`
- **AND** the existing behaviour for a missing file, a buffer that is too small
  and a null path or output SHALL be unchanged
- **AND** the result SHALL be await-safe with any timeout, including `0`

#### Scenario: Adaptive state round-trip

- **WHEN** `fun_read_file_in_memory` is called with a non-null `.adaptive`
  pointer
- **THEN** the state carried by that pointer SHALL be updated by the completed
  operation
- **AND** passing the same pointer to a later call SHALL continue the same
  adaptive history

#### Scenario: One-shot write uses the requested durability

- **WHEN** `fun_write_memory_to_file` or `fun_append_memory_to_file` is called
  with a durability mode other than `FILE_DURABILITY_ASYNC`
- **THEN** the operation SHALL complete only after the corresponding flush
  succeeds
- **AND** `FILE_DURABILITY_ASYNC` SHALL NOT issue a flush

#### Scenario: One-shot write does not truncate

- **WHEN** `fun_write_memory_to_file` writes fewer bytes than the file already
  holds, at any `FileMode`
- **THEN** the bytes beyond the written range SHALL be preserved
- **AND** the file size SHALL be the larger of the old size and
  `offset + bytes_to_write`

#### Scenario: One-shot write through a symbolic link

- **WHEN** `fun_write_memory_to_file` targets a symbolic link
- **THEN** the open SHALL follow the link and the target SHALL receive the data

## Constraints
- Input/output buffers must be pre-allocated with sufficient capacity  
- File paths must be valid and accessible to the calling process
- Different FileMode strategies SHOULD optimize for various access patterns
- Lock handles MUST be released with matching unlock calls
- Callbacks in file change notification SHOULD avoid blocking the monitoring thread
- A ring operation (`FILE_MODE_RING_BASED`, or `FILE_MODE_AUTO` once the adaptive
  state crosses the ring threshold) has no fallback: when `io_uring_setup`
  (Linux) or `CreateIoRing` (Windows) is refused or unavailable, the operation
  SHALL fail with the platform error. This is a deliberate choice, not an
  untreated edge.
- Positioned reads and writes on one `FileHandle` MUST be safe to call
  concurrently; closing a handle MUST NOT race an in-flight operation on it.
  Adaptive bookkeeping is atomic and best-effort under concurrency: two
  `FILE_MODE_AUTO` updates at once are last-writer-wins, which cannot affect a
  transfer.
- On Windows, an open handle shares read, write and delete access: it SHALL NOT
  prevent another process from writing the file or replacing it atomically.
  Exclusion remains `fun_lock_file`'s job.
- A file opened for a mapped read MUST NOT be truncated while the mapping is in
  use: the mapping cannot observe shrinkage, and touching a page that was a
  valid range when the mapping was created faults once the file has shrunk.
