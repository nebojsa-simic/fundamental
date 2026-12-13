# Spec Delta

## ADDED Requirements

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

## MODIFIED Requirements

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