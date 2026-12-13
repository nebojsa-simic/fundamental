# Stream Module Specification

## Purpose
Stream module provides asynchronous file I/O operations with buffering, allowing non-blocking read/write to files using platform-appropriate mechanisms.

## Requirements

### Requirement: Stream Creation
The stream module SHALL provide functions to open streams for file operations.

#### Scenario: Open read-only file stream
- **WHEN** fun_stream_create_file_read(file_path, buffer, buffer_size, file_mode) is called with valid params
- **THEN** FileStream for reading is created
- **AND** stream.status is ASYNC_PENDING initially
- **AND** caller-provided buffer is associated with stream

#### Scenario: Create file stream with invalid parameters
- **WHEN** fun_stream_open is called with NULL buffer or file_path
- **THEN** AsyncResult.status returns ASYNC_ERROR
- **AND** error.code indicates ERROR_CODE_NULL_POINTER

### Requirement: Stream Lifecycle
The stream module SHALL provide functions to close and destroy streams safely.

#### Scenario: Close stream properly
- **WHEN** fun_stream_close(stream) is called with valid stream
- **THEN** stream resources are released
- **AND** file handle is closed
- **AND** internal state is freed
- **AND** AsyncResult with ASYNC_COMPLETED status is returned

#### Scenario: Destroy stream instance
- **WHEN** fun_stream_destroy(stream) is called with valid stream
- **THEN** stream including internal resources is cleaned up
- **AND** memory occupied by stream is freed

### Requirement: Read Operations
The stream module SHALL provide functions for asynchronous read operations.

#### Scenario: Read from stream
- **WHEN** fun_stream_read(stream, bytes_read) is called with valid stream
- **THEN** data is read asynchronously into associated buffer
- **AND** bytes_read reports the amount actually read
- **AND** AsyncResult.status remains ASYNC_PENDING during operation

### Requirement: Write Operations
The stream module SHALL provide functions for asynchronous write operations.

#### Scenario: Write to stream
- **WHEN** fun_stream_write(stream, data, data_size) is called with valid stream and data
- **THEN** data is written asynchronously to the underlying file/device
- **AND** data_size bytes are written from the data buffer
- **AND** stream.position is updated to reflect the current location in file

### Requirement: Stream State Checks
The stream module SHALL provide functions to check stream operational status.

#### Scenario: Check read availability
- **WHEN** fun_stream_can_read(stream) is called with active stream
- **THEN** function returns true if data is available and not end-of-stream
- **WHEN** called with NULL or exhausted stream
- **THEN** function returns false

#### Scenario: Check write availability
- **WHEN** fun_stream_can_write(stream, requested_size) is called with available space
- **THEN** function returns true if stream can accommodate requested_size bytes
- **WHEN** stream has insufficient space or access
- **THEN** function returns false

#### Scenario: Check end-of-stream status
- **WHEN** fun_stream_is_end_of_stream(stream) is called
- **THEN** function returns true if stream has reached end
- **AND** returns false if more data may be available

#### Scenario: Check current position
- **WHEN** fun_stream_current_position(stream) is called with valid stream
- **THEN** function returns current byte position in file
- **WHEN** stream is NULL
- **THEN** function returns 0

### Requirement: Stream Failure Codes

Stream open, read and write operations SHALL report the cause of a failure with
a documented library code - the same codes the error capability defines for
file failures - instead of a raw platform number or an unrelated placeholder.

#### Scenario: Open a missing file

- **WHEN** `fun_stream_create_file_read` or `fun_stream_open` is called for a
  path that does not exist
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_FOUND`

#### Scenario: Open a directory

- **WHEN** a stream is opened on a directory in any mode
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_REGULAR`
- **AND** no file descriptor or handle is left open
- **AND** a later read or write on that stream reports
  `ERROR_CODE_FILE_NOT_OPEN`

#### Scenario: Read or write a stream whose open never ran

- **WHEN** `fun_stream_read` or `fun_stream_write` is called on a zeroed
  `FileStream` whose internal state is absent
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_OPEN`

#### Scenario: Permission denied at open

- **WHEN** the operating system denies access while opening a stream
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_PERMISSION_DENIED`

#### Scenario: Unclassified stream I/O failure

- **WHEN** a stream operation fails for a reason with no more specific code
- **THEN** the result is `ASYNC_ERROR` with `ERROR_CODE_FILE_IO_FAILED`

### Requirement: Stream Open Leaves No Usable Handle After Failure

When a stream open fails after the underlying descriptor or handle was created,
the stream SHALL close it and reset its recorded value so that no later
operation can use a closed or recycled descriptor or handle.

#### Scenario: Rejected non-regular file

- **WHEN** a read stream open rejects a directory after opening the descriptor
- **THEN** the descriptor or handle is closed
- **AND** the stream records it as absent, so `fun_stream_read` reports
  `ERROR_CODE_FILE_NOT_OPEN`

## Constraints
- Buffer memory must be managed by caller and freed separately  
- Streams SHALL be checked for validity before operations
- File handles SHALL be properly closed during cleanup
- Stream mode restrictions must be respected during I/O operations
