# Spec Delta: File

## ADDED Requirements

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

## MODIFIED Requirements

### Requirement: Reads past the end of a file fail cleanly

When `offset` plus `bytes_to_read` exceeds the file size observed when the read starts, `fun_read_file_in_memory` SHALL complete with `ASYNC_ERROR` and `ERROR_CODE_FILE_EOF` on the mmap and Linux IoRing strategies. The mmap strategy SHALL NOT map or copy beyond that observed size, because touching such a page raises a bus error (Linux) or an in-page exception (Windows) instead of returning an error. The Windows IoRing read strategy is exempt until it is replaced.

#### Scenario: Buffer larger than the file

- **WHEN** `fun_read_file_in_memory` is called on the mmap strategy for a file
  with fewer bytes than `bytes_to_read`
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the process SHALL NOT crash
- **AND** the error code SHALL be `ERROR_CODE_FILE_EOF`

#### Scenario: Offset beyond the end of the file

- **WHEN** `offset` is greater than the file size on the mmap strategy
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the error code SHALL be `ERROR_CODE_FILE_EOF`

#### Scenario: Short read on the Linux IoRing strategy

- **WHEN** `fun_read_file_in_memory` is called with `FILE_MODE_RING_BASED` for a
  file with fewer bytes than `bytes_to_read`
- **THEN** the result SHALL be `ASYNC_ERROR`
- **AND** the error code SHALL be `ERROR_CODE_FILE_EOF`

#### Scenario: Exact read still succeeds

- **WHEN** `offset == 0` and `bytes_to_read == file size`
- **THEN** the read SHALL succeed and copy exactly those bytes