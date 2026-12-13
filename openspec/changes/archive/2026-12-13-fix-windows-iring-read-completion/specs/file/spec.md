# Spec Delta: File

## MODIFIED Requirements

### Requirement: Reads past the end of a file fail cleanly

`fun_read_file_in_memory` SHALL complete with `ASYNC_ERROR` and `ERROR_CODE_FILE_EOF` when `offset` plus `bytes_to_read` exceeds the file size, with `bytes_to_read` greater than `0`, on all strategies. The mmap strategy SHALL NOT map or copy beyond the file size observed when the read starts, because touching such a page raises a bus error (Linux) or an in-page exception (Windows). A consumed or stray ring completion is a known limitation until per-request routing exists.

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

## ADDED Requirements

### Requirement: File completion implies the requested bytes were transferred

`fun_read_file_in_memory`, `fun_write_memory_to_file` and `fun_append_memory_to_file` SHALL report `ASYNC_COMPLETED` only after exactly the requested number of bytes have been transferred. A poll that has not observed this request's transfer SHALL leave the result `ASYNC_PENDING`; a poll that cannot read the completion queue SHALL fail the result instead. A ring completion consumed by or left for another request is a known limitation until completions are routed per request.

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