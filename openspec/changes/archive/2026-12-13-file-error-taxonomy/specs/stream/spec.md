# Spec Delta: Stream

## ADDED Requirements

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