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
The file module SHALL provide functionality to monitor file changes using platform APIs.

#### Scenario: Register for file change notifications
- **WHEN** fun_register_file_change_notification(path, callback) is called
- **THEN** system subscribes to platform file monitoring (inotify, FSEvents, etc.)
- **AND** callback function is invoked when changes are detected on the file
- **AND** AsyncResult indicates completion or error status

#### Scenario: Unregister file notification  
- **WHEN** fun_unregister_file_change_notification(path) is called
- **THEN** file change monitoring is cancelled for specified path
- **AND** no further callbacks are delivered for that file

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

## Constraints
- Input/output buffers must be pre-allocated with sufficient capacity  
- File paths must be valid and accessible to the calling process
- Different FileMode strategies SHOULD optimize for various access patterns
- Lock handles MUST be released with matching unlock calls
- Callbacks in file change notification SHOULD avoid blocking the monitoring thread
